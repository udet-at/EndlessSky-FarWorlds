// Storybot: plays the Far Worlds story through the real game logic, without rendering.
//
// It is linked against the object files of an Endless Sky 0.11.4 build (see build.sh). It creates a pilot with the
// "far worlds" start (or, with START=default, a pilot who has just finished the main campaign), answers every
// conversation, travels along the real map, saves and reloads at random, and writes a transcript. What it chooses is
// decided by a persona: a list of weights for the things that a choice does.
//
// Limits: ships do not actually fly or fight. Fights are decided by a die roll, and escorts always keep up.
#include "audio/Audio.h"
#include "Conversation.h"
#include "ConversationPanel.h"
#include "CustomEvents.h"
#include "DataFile.h"
#include "DataNode.h"
#include "DataWriter.h"
#include "Date.h"
#include "DialogPanel.h"
#include "Endpoint.h"
#include "Files.h"
#include "GameAction.h"
#include "GameData.h"
#include "GameEvent.h"
#include "GameWindow.h"
#include "Gamerules.h"
#include "Government.h"
#include "Logger.h"
#include "Messages.h"
#include "Mission.h"
#include "News.h"
#include "NPC.h"
#include "Outfit.h"
#include "PilotProfile.h"
#include "Planet.h"
#include "PlayerInfo.h"
#include "Politics.h"
#include "PluginManager.h"
#include "Port.h"
#include "Preferences.h"
#include "Ship.h"
#include "ShipEvent.h"
#include "StartConditions.h"
#include "StellarObject.h"
#include "System.h"
#include "SystemEntry.h"
#include "TaskQueue.h"
#include "TextArea.h"
#include "UI.h"
#include "Fleet.h"
#include "Variant.h"
#include "Weapon.h"
#include "Wormhole.h"

#include <SDL2/SDL.h>
#include <algorithm>
#include <cmath>
#include <fstream>
#include <iostream>
#include <map>
#include <random>
#include <regex>
#include <set>
#include <sstream>
#include <thread>

using namespace std;

struct Persona {
	string name;
	map<string, double> want;   // substring of an action line -> weight
	double noise = .5;          // random tie breaking / erratic behaviour
	double loseEscort = 0.;     // chance that a ship to be saved is lost
	double skipOptional = 0.;   // chance to ignore an optional mission for a while
	double deferChance = .1;
	set<string> shun;           // planets to stay away from until the war
	double abortChance = 0.;    // chance, at each step, to abort a story mission
	int finalDays = 420;
	bool rush = false;          // go straight for the main line when it is available
};

static mt19937 rng;
static double R() { return uniform_real_distribution<double>(0, 1)(rng); }
static int errorsLogged = 0;
static vector<string> errorText;
static ofstream *tr = nullptr;
static void T(const string &s) { if(tr) *tr << s << "\n"; }
static vector<string> problems;
static void Problem(const string &s) { T("!! PROBLEM: " + s); problems.push_back(s); }

static PlayerInfo *thePlayer = nullptr;

class Bot {
public:
	Bot(const Persona &p, const string &startName) : p(p) {
		player.Clear();
		shared_ptr<PilotProfile> pilot = PilotProfile::NewProfile();
		Gamerules rules = *GameData::GamerulesPresets().Get("Default");
		pilot->New(rules);
		const StartConditions *start = nullptr;
		for(const auto &it : GameData::StartOptions()) if(it.Identifier() == startName) start = &it;
		if(!start) throw runtime_error("no start " + startName);
		player.New(*start, pilot);
		// A pilot who has flown the main campaign rather than used the start scenario.
		if(startName == "default") {
			player.Accounts().AddCredits(20000000);
			player.BuyShip(GameData::Ships().Get("Falcon"), "Old Faithful");
			player.date = Date(12, 6, 3016);
			player.AddEvent(*GameData::Events().Get("far: after the war"), player.GetDate());
			player.Conditions().Set("main plot completed", 1);
			player.SetName("Ada", "Vance-Test");
		}
		startConv = *start->GetConversation();
		if(startName != "default") ui.Push(new ConversationPanel(player, startConv));
		where = "start";
		Drain();
		Land(player.GetPlanet(), true);
	}

	Persona p;
	PlayerInfo &player = *thePlayer;
	UI ui;
	Conversation startConv;
	string where;
	int landings = 0, saves = 0;
	map<string, int> visits;
	set<string> seenDone;

	int64_t C(const string &c) const { return player.Conditions().Get(c); }

	// ---- choosing ----
	double ActionValue(const Conversation &c, int node) {
		DataWriter w; c.GetAction(node).Save(w);
		string s = w.SaveToString(); double v = 0;
		istringstream in(s); string l;
		while(getline(in, l)) for(const auto &[k, x] : p.want) if(l.find(k) != string::npos) v += x * ((l.find("-=") != string::npos || l.find("--") != string::npos) ? -1 : 1);
		return v;
	}
	double Value(const Conversation &c, int node, set<int> seen, double discount) {
		double v = 0;
		while(true) {
			if(node < 0) {
				if(node == Endpoint::ACCEPT || node == Endpoint::LAUNCH) return v + discount * 1.;
				if(node == Endpoint::DECLINE || node == Endpoint::FLEE) return v - discount * .2;
				if(node == Endpoint::DEFER || node == Endpoint::DEPART) return v - discount * 3.;
				return v - 50;
			}
			if(!seen.insert(node).second) return v - .3;
			if(c.IsChoice(node)) {
				if(c.Choices(node) == 0) return v; // name prompt
				double best = -1e9;
				for(int i = 0; i < c.Choices(node); ++i)
					if(c.ShouldDisplayNode(node, i) && c.ChoiceIsActive(node, i))
						best = max(best, Value(c, c.NextNodeForChoice(node, i), seen, discount * .9));
				return v + (best < -1e8 ? 0 : best);
			}
			if(c.IsBranch(node)) { node = c.NextNodeForChoice(node, !c.Conditions(node).Test()); continue; }
			if(c.IsAction(node)) v += discount * ActionValue(c, node);
			else if(!c.ShouldDisplayNode(node)) { node = c.StepToNextNode(node); continue; }
			node = c.NextNodeForChoice(node, 0);
		}
	}
	static string Clean(string s) { for(char &ch : s) if(ch == '\0') ch = ' '; return s; }

	void Drain() {
		for(int guard = 0; guard < 2000; ++guard) {
			ui.PushOrPop();
			shared_ptr<Panel> top = ui.Top();
			if(!top) return;
			if(auto *cp = dynamic_cast<ConversationPanel *>(top.get())) { Talk(cp); continue; }
			if(auto *dp = dynamic_cast<DialogPanel *>(top.get())) {
				T("[dialog @" + where + "] " + Clean(dp->text ? dp->text->text : ""));
				bool ok = !dp->isMission || R() > .3;
				dp->activeButton = ok ? 1 : 2;
				dp->KeyDown(SDLK_RETURN, 0, Command(), true);
				continue;
			}
			ui.Pop(top.get());
		}
		Problem("UI loop at " + where);
	}
	void Talk(ConversationPanel *cp) {
		size_t shown = 0; int guard = 0;
		auto dump = [&]() {
			size_t i = 0;
			for(const auto &para : cp->text) { if(i++ < shown) continue; T("| " + Clean(para.wrap.text)); }
			shown = cp->text.size();
		};
		T("[talk @" + where + (cp->caller ? " " + cp->caller->TrueName() : "") + "]");
		dump();
		while(cp->node >= 0 && ++guard < 200) {
			const Conversation &c = cp->conversation; int node = cp->node;
			if(cp->choices.empty()) { cp->firstName = "Ada"; cp->lastName = "Vance-Test"; cp->KeyDown(SDLK_RETURN, 0, Command(), true); if(cp->node == node) cp->KeyDown(SDLK_RETURN, 0, Command(), true); dump(); continue; }
			vector<pair<double, int>> opts; int n = 0;
			for(const auto &ch : cp->choices) {
				if(c.ChoiceIsActive(node, ch.second)) {
					double v = Value(c, c.NextNodeForChoice(node, ch.second), {node}, 1.) + p.noise * (R() * 2. - 1.) * 2.;
					opts.emplace_back(v, n);
				}
				++n;
			}
			if(opts.empty()) { Problem("no active choices at " + where); break; }
			auto best = max_element(opts.begin(), opts.end());
			int pick = best->second;
			auto it = next(cp->choices.begin(), pick);
			T("> " + Clean(it->first.wrap.text) + "   (of " + to_string(cp->choices.size()) + ")");
			++shown;
			cp->Goto(c.NextNodeForChoice(node, it->second), pick);
			dump();
		}
		if(guard >= 200) Problem("endless conversation at " + where);
		static const map<int, string> ends = {{Endpoint::ACCEPT, "accept"}, {Endpoint::DECLINE, "decline"}, {Endpoint::DEFER, "defer"}};
		auto e = ends.find(cp->node);
		T("= " + (e == ends.end() ? to_string(cp->node) : e->second));
		cp->Exit();
	}

	// ---- landing ----
	bool Ours(const Mission &m) const { return !m.TrueName().compare(0, 4, "Far ") || m.TrueName() == "Main Plot Completed Date"; }
	void Offers() {
		for(int guard = 0; guard < 200; ++guard) {
			if(player.IsDead()) { Problem("player died"); return; }
			if(player.ShouldLaunch()) return;
			Mission *m = player.MissionToOffer(Mission::LANDING);
			if(!m && player.GetPlanet()->GetPort().HasService(Port::ServicesType::OffersMissions)) m = player.MissionToOffer(Mission::SPACEPORT);
			if(!m) break;
			if(!Ours(*m)) {
				if(m->TrueName().find("Free Worlds") != string::npos || getenv("SHOWALL")) T("(vanilla offer: " + m->TrueName() + ")");
				vanilla.insert(m->TrueName());
				player.MissionCallback(Endpoint::DECLINE); continue;
			}
			string id = m->TrueName();
			where = "offer " + id; ++offered[id];
			T("[offer] " + id + " at " + player.GetPlanet()->TrueName());
			m->Do(Mission::OFFER, player, &ui);
			Drain();
		}
		ReportMissions();
		Late();
	}
	// Missions that became available during this landing, after missions had been created.
	void Late() {
		if(!player.GetPlanet()) return;
		set<string> have;
		for(const Mission &m : player.availableMissions) have.insert(m.TrueName());
		for(const Mission &m : player.Missions()) have.insert(m.TrueName());
		for(const auto &[n, m] : GameData::Missions()) if(!n.compare(0, 11, "Far Worlds:") && !have.contains(n) && m.CanOffer(player)) { T("[late] " + n + " at " + player.GetPlanet()->TrueName()); late[n + " @ " + player.GetPlanet()->TrueName()]++; }
	}
	map<string, int> late;
	map<string, int> offered; set<string> vanilla;
	map<string, string> state;
	void ReportMissions() {
		for(const auto &[n, m] : GameData::Missions()) {
			if(n.compare(0, 4, "Far ")) continue;
			string s; for(string k : {"offered", "active", "done", "failed", "declined", "aborted"}) if(int64_t v = C(n + ": " + k)) s += k + "=" + to_string(v) + " ";
			if(s != state[n]) { state[n] = s; T("[mission] " + n + ": " + s); }
		}
	}
	void Land(const Planet *planet, bool first = false) {
		++landings; ++visits[planet->TrueName()];
		player.SetPlanet(planet);
		for(const auto &s : player.Ships()) s->SetPlanet(planet);
		T("== land " + planet->TrueName() + " (" + player.GetSystem()->TrueName() + ") " + player.GetDate().ToString());
		where = "land " + planet->TrueName();
		// Panels that were pushed first are seen last, exactly as in the game.
		player.Land(ui);
		Drain();
		Offers();
		if(getenv("SNAP") && player.GetPlanet()) { char b[16]; snprintf(b, 16, "%03d", landings); player.Save(string(getenv("SNAP")) + "/" + b + " " + planet->TrueName() + ".txt"); }
		Jobs();
		NewsCheck(planet);
	}
	void NewsCheck(const Planet *planet) {
		for(const auto &it : GameData::SpaceportNews()) {
			const News &n = it.second;
			if(it.first.compare(0, 4, "far ")) continue;
			if(!n.IsEmpty() && n.Matches(planet)) { newsSeen.insert(it.first); if(R() < .3) T("[news " + it.first + "] " + n.SpeakerName() + ": " + Format(n.Message())); }
		}
	}
	string Format(string s) { return s; }
	set<string> newsSeen, jobsSeen;
	void Jobs() {
		vector<const Mission *> list;
		for(const Mission &m : player.AvailableJobs()) if(Ours(m)) { list.push_back(&m); if(jobsSeen.insert(m.TrueName()).second) T("[job] " + m.DisplayName() + ": " + m.Description()); }
		int act = 0; for(const Mission &m : player.Missions()) act += m.IsAtLocation(Mission::JOB);
		if(!list.empty() && act < 2 && R() < .25) {
			const Mission *m = list[rng() % list.size()];
			if(m->CanAccept(player)) { string id = m->TrueName(); where = "job " + id; player.AcceptJob(*m, ui); Drain(); ++jobsTaken; }
		}
	}
	int jobsTaken = 0;

	bool SaveLoad() {
		if(!player.GetPlanet()) return true;
		// Missions that are about to fail are removed one step earlier when a game is loaded. That is not a difference.
		set<string> failing;
		for(const Mission &x : player.Missions()) if(x.IsFailed() || (!x.toFail.IsEmpty() && x.toFail.Test())) failing.insert(x.TrueName());
		auto snap = [&]() {
			string out, l; DataWriter w; player.Conditions().Save(w); istringstream in(w.SaveToString());
			while(getline(in, l)) if(none_of(failing.begin(), failing.end(), [&](const string &f) { return l.find(f) != string::npos; })) out += l + "\n";
			for(const Mission &x : player.Missions()) if(!failing.contains(x.TrueName())) out += "M " + x.TrueName() + "\n";
			return out;
		};
		string a = snap();
		string path = (Files::Saves() / "storybot.txt").string();
		player.Save(path);
		auto pilot = player.Pilot();
		int before = errorsLogged;
		player.Clear();
		player.Load(path, pilot);
		where = "load"; player.Land(ui); Drain();
		string b = snap(); ++saves;
		// A mission that is about to fail does so while the game is being loaded, and may set conditions as it goes.
		if(a != b && !failing.empty()) T("(differs after loading, because a mission failed)");
		else if(a != b) { Problem("save/load mismatch"); ofstream("before.txt") << a; ofstream("after.txt") << b; }
		if(errorsLogged != before) Problem("errors while loading a save");
		Offers();
		return true;
	}

	// ---- travel ----
	static vector<const Planet *> LandablesIn(const System *s) { vector<const Planet *> v; for(const StellarObject &o : s->Objects()) if(o.HasValidPlanet() && !o.GetPlanet()->IsWormhole()) v.push_back(o.GetPlanet()); return v; }
	map<const System *, pair<const System *, bool>> Reach(const System *from) {
		map<const System *, pair<const System *, bool>> prev; prev[from] = {nullptr, false};
		vector<const System *> q{from};
		for(size_t i = 0; i < q.size(); ++i) {
			const System *s = q[i];
			for(const System *t : s->Links()) if(!t->Inaccessible() && !prev.contains(t)) { prev[t] = {s, false}; q.push_back(t); }
			for(const StellarObject &o : s->Objects()) if(o.HasValidPlanet() && o.GetPlanet()->IsWormhole() && o.GetPlanet()->IsAccessible(player.Flagship())) {
				const System *t = &o.GetPlanet()->GetWormhole()->WormholeDestination(*s);
				if(t != s && t->IsValid() && !t->Inaccessible() && !prev.contains(t)) { prev[t] = {s, true}; q.push_back(t); }
			}
		}
		return prev;
	}
	void Leave() {
		if(!player.GetPlanet()) return;
		if(!player.TakeOff(ui, true)) Problem("could not take off");
		Drain();
		for(const auto &s : player.Ships()) s->SetPlanet(nullptr);
		player.SetPlanet(nullptr);
		player.UpdateMissionNPCs();
		Fight();
	}
	void Fight() {
		shared_ptr<Ship> flag = player.FlagshipPtr(); const System *here = player.GetSystem();
		vector<pair<const NPC *, shared_ptr<Ship>>> list;
		for(const Mission &m : player.Missions()) for(const NPC &n : m.NPCs()) if(n.ShouldSpawn()) for(const auto &s : n.Ships()) if(s->GetSystem() == here && !s->IsDestroyed()) list.emplace_back(&n, s);
		for(auto &[n, s] : list) {
			where = "npc " + s->GivenName();
			player.HandleEvent(ShipEvent(flag, s, ShipEvent::ENCOUNTER), ui); Drain();
		}
		for(auto &[n, s] : list) {
			if(s->IsDestroyed()) continue;
			where = "npc " + s->GivenName();
			auto hit = [&](int type) { T("[event] " + s->GivenName() + " type " + to_string(type)); if(type & ShipEvent::DESTROY) s->Destroy(); player.HandleEvent(ShipEvent(flag, s, type), ui); Drain(); };
			if((n->failIf & ShipEvent::DESTROY) && R() < p.loseEscort) hit(ShipEvent::DESTROY);
			else if(n->succeedIf & ShipEvent::BOARD) { hit(ShipEvent::DISABLE); hit(ShipEvent::BOARD); }
			else if(n->succeedIf & ShipEvent::DESTROY) { if(R() < .85) hit(ShipEvent::DESTROY); }
			else if(n->mustEvade && R() < .6) hit(ShipEvent::DESTROY);
			else if(s->GetGovernment()->IsEnemy() && !s->GetPersonality().IsStaying()) { if(R() < .5) hit(ShipEvent::DESTROY); }
		}
	}
	void Hop(const System *to, bool wormhole) {
		const System *from = player.GetSystem();
		for(const auto &s : player.Ships()) s->SetSystem(to);
		for(const Mission &m : player.Missions()) for(const NPC &n : m.NPCs()) for(const auto &s : n.Ships())
			if(!s->IsDestroyed() && s->GetSystem() == from && (s->GetPersonality().IsEscort() || n.mustAccompany || (s->GetPersonality().IsHunting() && R() < .5))) s->SetSystem(to);
		if(wormhole) for(const StellarObject &o : from->Objects()) if(o.HasValidPlanet() && o.GetPlanet()->IsWormhole()) player.Visit(*o.GetPlanet());
		player.SetSystemEntry(wormhole ? SystemEntry::WORMHOLE : SystemEntry::HYPERDRIVE);
		player.SetSystem(*to);
		player.AdvanceDate();
		T("-- enter " + to->TrueName() + (wormhole ? " (wormhole)" : ""));
		where = "enter " + to->TrueName();
		player.HandleEvent(ShipEvent(player.FlagshipPtr(), player.FlagshipPtr(), ShipEvent::JUMP), ui);
		player.CreateEnteringMissions();
		Drain();
		for(int g = 0; g < 50 && player.HasAvailableInflightMissions(); ++g) {
			Mission *m = player.EnteringMission(); if(!m) break;
			if(!Ours(*m)) { player.MissionCallback(Endpoint::DECLINE); continue; }
			where = "entering " + m->TrueName(); ++offered[m->TrueName()]; T("[offer in flight] " + m->TrueName());
			m->Do(Mission::OFFER, player, &ui); Drain();
		}
		Fight();
	}
	bool TravelTo(const System *dest) {
		if(player.GetSystem() == dest) { Leave(); return true; }
		auto prev = Reach(player.GetSystem());
		if(!prev.contains(dest)) return false;
		vector<pair<const System *, bool>> path;
		for(const System *s = dest; prev[s].first; s = prev[s].first) path.emplace_back(s, prev[s].second);
		reverse(path.begin(), path.end());
		Leave();
		for(auto &[s, w] : path) { Hop(s, w); if(player.IsDead()) return true; }
		return true;
	}
	const System *SystemOf(const Planet *pl) { for(const auto &it : GameData::Systems()) if(it.second.IsValid()) for(const StellarObject &o : it.second.Objects()) if(o.HasValidPlanet() && o.GetPlanet() == pl) return &it.second; return nullptr; }
	bool Go(const Planet *pl, bool report = false) {
		const System *s = SystemOf(pl);
		if(!s) { if(report) Problem("planet has no system: " + pl->TrueName()); return false; }
		if(!Reach(player.GetSystem()).contains(s)) { if(report) Problem("cannot reach " + pl->TrueName() + " from " + player.GetSystem()->TrueName()); return false; }
		TravelTo(s);
		if(player.IsDead()) return false;
		if(!pl->CanLand(*player.Flagship()) && !player.HasClearance()) {
			player.SetPlanet(pl); bool ok = player.HasClearance(); player.SetPlanet(nullptr);
			if(!ok && pl->GetBribeFraction() > 0. && !report) { GameData::GetPolitics().BribePlanet(pl, false); ok = pl->CanLand(*player.Flagship()); }
			if(!ok) {
				if(report && Main(wanted)) Problem("not allowed to land on " + pl->TrueName() + " for " + wanted); else if(report) ++refused[pl->TrueName()];
				else { ++refused[pl->TrueName()]; }
				// Find somewhere else.
				for(const Planet *q : LandablesIn(player.GetSystem())) if(q->CanLand(*player.Flagship())) { Land(q); return false; }
				return false;
			}
		}
		Land(pl);
		return true;
	}
	map<string, int> refused; string wanted;

	// ---- the main loop ----
	bool Main(const string &n) const { return !n.compare(0, 11, "Far Worlds:"); }
	bool Shuns(const Planet *pl) { return p.shun.contains(pl->TrueName()) && !C("far: war"); }
	const Mission *NextMission() {
		vector<const Mission *> v;
		for(const Mission &m : player.Missions()) {
			if(!Ours(m) || !m.Destination() || !m.IsVisible() || (Shuns(m.Destination()) && m.TrueName() != "Far Worlds: Taken")) continue;
			if(m.TrueName() == "Far Worlds: The Way Back" && !C("far: way open")) continue;
			if(m.Destination() == player.GetPlanet() && NpcTarget(m) == nullptr && R() < .5) continue;
			v.push_back(&m);
		}
		if(v.empty()) return nullptr;
		return v[rng() % v.size()];
	}
	const System *NpcTarget(const Mission &m) {
		for(const NPC &n : m.NPCs()) if(n.ShouldSpawn() && (n.succeedIf & (ShipEvent::BOARD | ShipEvent::DESTROY)) && !n.HasSucceeded(player.GetSystem()))
			for(const auto &s : n.Ships()) if(!s->IsDestroyed() && s->GetSystem()) return s->GetSystem();
		return nullptr;
	}
	bool Progress() {
		string s; for(const auto &it : state) s += it.second; bool r = s != lastState; lastState = s; return r;
	}
	string lastState;
	void Wander() {
		static const vector<string> far = {"Selvage Light", "Cairn", "Lantern", "Colophon", "The Exchange", "Contango", "Forfeit", "Tillage", "Canticle", "Vesper", "Tenor Yards", "The Quiet House", "The Choir", "Deep Quiet", "Cradle", "The Arbor", "Whim", "Sixpence"};
		static const vector<string> home = {"Pugglemug", "Shiver", "Luna", "Mere", "New Boston", "Poseidos", "Earth"};
		bool inFar = player.GetPlanet() && player.GetPlanet()->Attributes().contains("far worlds");
		const vector<string> &list = C("far: epilogue") ? (R() < .7 ? far : home) : inFar || C("far: met the pug") ? far : home;
		// Somebody who has dropped the mission may still fly through the door.
		if(C("Far Worlds: Letter Two: done") && !C("far: met the pug") && R() < .4 && Go(GameData::Planets().Get("The Parlor"))) return;
		for(int i = 0; i < 20; ++i) {
			const string &n = list[rng() % list.size()]; const Planet *pl = GameData::Planets().Get(n);
			if(pl == player.GetPlanet() || Shuns(pl)) continue;
			if(Go(pl)) return;
		}
	}
	string Run() {
		int stuck = 0;
		for(int step = 0; step < 700; ++step) {
			if(player.IsDead()) return "DEAD";
			if(C("far: epilogue") && (stuck > 60 || C("days since start") - C("far: home day") > p.finalDays)) break;
			if(R() < .12) SaveLoad();
			if(p.abortChance && R() < p.abortChance) {
				vector<const Mission *> v; for(const Mission &x : player.Missions()) if(Main(x.TrueName()) && x.IsVisible()) v.push_back(&x);
				if(!v.empty()) { const Mission *x = v[rng() % v.size()]; where = "abort " + x->TrueName(); T("[abort] " + x->TrueName()); player.RemoveMission(Mission::ABORT, *x, ui); Drain(); }
			}
			const Mission *m = NextMission();
			if(m && R() < p.skipOptional && !C("far: epilogue")) m = nullptr;
			if(m) {
				const System *t = NpcTarget(*m); const Planet *d = m->Destination(); string id = m->TrueName(); wanted = id;
				if(t && t != player.GetSystem()) { if(!TravelTo(t)) Problem("cannot reach npc of " + id + " in " + t->TrueName()); }
				else if(t) Leave();
				if(!Go(d, true)) { ++fails[id]; if(!Main(id) && fails[id] > 2) { T("(gave up job " + id + ")"); fails[id] = 0; player.RemoveMission(Mission::ABORT, *m, ui); Drain(); } else if(fails[id] > 6) { Problem("gave up on " + id); return "STUCK"; } }
				if(player.GetPlanet() == nullptr) { for(const Planet *q : LandablesIn(player.GetSystem())) if(q->CanLand(*player.Flagship())) { Land(q); break; } if(!player.GetPlanet()) Wander(); }
			}
			else Wander();
			if(!player.GetPlanet()) { Problem("in space with nowhere to land, " + player.GetSystem()->TrueName()); return "STUCK"; }
			if(Progress()) stuck = 0; else ++stuck;
			if(stuck > 90 && !C("far: epilogue")) { Problem("nothing new for 90 landings"); return "STUCK"; }
			if(stuck > 20 && R() < .3) player.AdvanceDate(5);
		}
		return C("far: epilogue") ? "HOME" : "UNFINISHED";
	}
	map<string, int> fails;
};

int main(int argc, char *argv[])
{
	// storybot --resources X --config Y -- personafile seeds outdir
	vector<string> args; vector<char *> es{argv[0]}; bool mine = false;
	for(int i = 1; i < argc; ++i) { if(string(argv[i]) == "--") mine = true; else if(mine) args.push_back(argv[i]); else es.push_back(argv[i]); }
	es.push_back(nullptr);
	Files::Init(es.data());
	Logger::SetLogCallback([](const string &m, Logger::Level level) { if(level != Logger::Level::INFO && m.find("Cannot reach target system") == string::npos) { ++errorsLogged; if(errorText.size() < 40) errorText.push_back(m); T("!! LOG " + m); } });
	Preferences::Load(); PluginManager::LoadSettings();
	TaskQueue queue;
	{
		thePlayer = new PlayerInfo();
		auto f = GameData::BeginLoad(queue, *thePlayer, true, false, true); f.wait();
	}
	GameData::FinishLoading();
	Preferences::Set("Rehire extra crew when lost", false);
	int loadErrors = errorsLogged;
	cerr << "loaded, " << loadErrors << " errors\n"; for(auto &e : errorText) cerr << "  " << e << "\n"; errorText.clear();

	if(args[0] == "strength") {
		auto show = [](const Ship &s0) { Ship s(s0); s.FinishLoading(true); double dps = 0; for(const auto &h : s.Weapons()) if(h.GetOutfit()) { const auto w = h.GetOutfit()->GetWeapon(); if(w) dps += (w->ShieldDamage() + w->HullDamage()) * 30. / max(1., w->Reload()); } printf("   %-22s hp %6.0f+%-6.0f regen %5.1f dps %6.0f cost %.1fM speed %.0f\n", s.TrueModelName().c_str(), s.Attributes().Get("shields"), s.Attributes().Get("hull"), s.Attributes().Get("shield generation") * 60, dps, s.Cost() / 1e6, s.MaxVelocity() * 60); };
		show(*GameData::Ships().Get("Corvette"));
		for(string m : {"Falcon", "Bactrian", "Leviathan", "Firebird"}) show(*GameData::Ships().Get(m));
		for(const auto &[n, m] : GameData::Missions()) if(!n.compare(0, 4, "Far ")) {
			bool any = false;
			for(const NPC &x : m.NPCs()) { if(!any) printf("%s\n", n.c_str()); any = true; printf("  npc %s succeed %d fail %d\n", x.government ? x.government->TrueName().c_str() : "?", x.succeedIf, x.failIf); for(const auto &s : x.ships) show(*s); for(const auto &fl : x.fleets) for(const auto &v : fl->variants) { printf("   - variant\n"); for(const Ship *s : v.ships) show(*s); } }
		}
		fflush(stdout); _Exit(0);
	}
	vector<Persona> ps; string startName = getenv("START") ? getenv("START") : "far worlds";
	DataFile pf{filesystem::path(args[0])};
	for(const DataNode &n : pf) if(n.Token(0) == "persona") {
		Persona q; q.name = n.Token(1);
		for(const DataNode &c : n) {
			if(c.Token(0) == "want") q.want[c.Token(1)] = c.Value(2);
			else if(c.Token(0) == "noise") q.noise = c.Value(1);
			else if(c.Token(0) == "lose") q.loseEscort = c.Value(1);
			else if(c.Token(0) == "abort") q.abortChance = c.Value(1);
			else if(c.Token(0) == "skip") q.skipOptional = c.Value(1);
			else if(c.Token(0) == "shun") for(int i = 1; i < c.Size(); ++i) q.shun.insert(c.Token(i));
			else if(c.Token(0) == "days") q.finalDays = c.Value(1);
		}
		ps.push_back(q);
	}
	int s0 = stoi(args[1]), s1 = stoi(args[2]); string out = args[3];
	string only = args.size() > 4 ? args[4] : "";
	for(const Persona &q : ps) for(int s = s0; s < s1; ++s) {
		if(!only.empty() && q.name != only) continue;
		rng.seed(s * 7919 + hash<string>()(q.name) % 100003);
		string base = out + "/" + q.name + "-" + to_string(s);
		ofstream f(base + ".txt"); tr = &f; problems.clear(); int e0 = errorsLogged;
		string result; ostringstream sum;
		try {
			Bot b(q, startName); result = b.Run();
			string end; for(string k : {"walk away", "harmony", "silence", "waking", "dominion", "good piece", "flip"}) if(b.C("far: ending " + k)) end += (end.empty() ? "" : "+") + k;
			if(result == "HOME" && (end.empty() || end.find('+') != string::npos)) Problem("endings: '" + end + "'");
			sum << q.name << "-" << s << " " << result << " ending=" << (end.empty() ? "-" : end) << " landings=" << b.landings << " days=" << b.C("days since start") << " home=" << b.C("far: home day") << " saves=" << b.saves << " jobs=" << b.jobsTaken << " errors=" << errorsLogged - e0;
			for(string k : {"mercy", "ledger", "order", "liberty", "ambition", "static", "obeys", "defies", "clues", "threads", "calibration", "surprises", "ysa trust", "voice trust"}) sum << " " << k.substr(0, 4) << "=" << b.C("far: " + k);
			T("\n### conditions"); { DataWriter w; b.player.Conditions().Save(w); istringstream in(w.SaveToString()); string l; while(getline(in, l)) if(l.find("far: ") != string::npos || l.find("Far ") != string::npos) T(l); }
			T("### offered"); for(auto &[k, v] : b.offered) T(k + " x" + to_string(v));
			T("### refused"); for(auto &[k, v] : b.refused) T(k + " x" + to_string(v));
			T("### late"); for(auto &[k, v] : b.late) T(k + " x" + to_string(v)); T("### news"); for(auto &k : b.newsSeen) T(k);
			T("### vanilla"); for(auto &k : b.vanilla) T(k);
			T("### active at end"); for(const Mission &m : b.player.Missions()) T(m.TrueName() + (m.Destination() ? " -> " + m.Destination()->TrueName() : ""));
		} catch(const exception &x) { result = "EXCEPTION"; Problem(x.what()); sum << q.name << "-" << s << " EXCEPTION " << x.what(); }
		cout << sum.str(); for(auto &x : problems) cout << "\n    ! " << x; cout << endl;
	}
	if(!errorText.empty()) { cout << "LOGGED ERRORS:\n"; for(auto &x : errorText) cout << "  " << x << "\n"; }
	cout.flush(); _Exit(0);
}
