// ReImagined (A10): see statsrows.h

#include <stdio.h>
#include <string.h>

#include "reimagined/achievements/statsrows.h"

struct Known { const char *key, *label; };

static const Known KNOWN [] = {
    { "a10.seconds_played",         "Time played (h:mm)" },
    { "a3.profiles_created",        "Agents created" },
    { "a3.hardcore_profiles_created","Hardcore agents created" },
    { "a3.deaths_normal",           "Agents lost (normal)" },
    { "a3.deaths_hardcore",         "Agents lost (hardcore)" },
    { "a3.saves",                   "Saves" },
    { "a3.slot_saves",              "Slot saves" },
    { "a3.slot_loads",              "Slot loads" },
    { "a4.connections",             "Connections made" },
    { "a4.longest_route",           "Longest route (hops)" },
    { "a4.reconnects",              "Reconnects" },
    { "a4.routes_saved",            "Routes saved" },
    { "a4.routes_connected",        "Saved routes used" },
    { "a4.credentials_remembered",  "Logins remembered" },
    { "a5.lines_added",             "Note lines written" },
    { "a5.checklist_items_done",    "Checklist items done" },
    { "a5.pastes",                  "Pastes into notes" },
    { "a10.best_uplink_score",      "Best Uplink score" },
    { "a10.best_neuromancer_score", "Best Neuromancer score" },
    { "a10.best_balance",           "Best bank balance" },
    { "a10.most_systems_hacked",    "Most systems hacked (one agent)" },
    { "a10.most_people_hurt",       "Most people hurt (one agent)" },
    { "a10.most_high_security_hacks","Most high security hacks (one agent)" },
    { "c7.ransom_locked",           "Systems held for ransom" },
    { "c7.ransom_paid",             "Ransoms paid" },
    { "c7.ransom_credits",          "Ransom credits" },
    { "c7.botnet_recruited",        "Botnet nodes recruited" },
    { "c7.botnet_most_nodes",       "Largest botnet" },
    { "c7.botnet_floods",           "Botnet floods" },
    { "c7.botnet_rent_credits",     "Botnet rent credits" },
    { "c7.implant_shipped",         "Implanted updates shipped" },
    { "c7.implant_sale_credits",    "Access list sales (credits)" },
    // ReImagined (A10): counters of the other features
    { "saves",                        "Saves (legacy)" },
    { "b2.cracks_started",            "Password cracks started" },
    { "b2.lockouts",                  "Lockouts" },
    { "b2.systems_bypassed",          "Systems bypassed" },
    { "b3.story_missions_done",       "Story missions completed" },
    { "b3.story_missions_failed",     "Story missions failed" },
    { "b3.ngplus_agents",             "New Game Plus agents" },
    { "b3.endings_both",              "Both storylines finished" },
    { "b3.ending.sinkhole",           "Sinkhole endings" },
    { "b3.ending.echoes",             "Echoes endings" },
    { "b6.chains_completed",          "Mission chains completed" },
    { "b6.investigations_completed",  "Investigations completed" },
    { "b6.timed_completed",           "Timed missions completed" },
    { "b6.timed_failed",              "Timed missions failed" },
    { "c1.threats",                   "Threats detected" },
    { "c1.intrusions_blocked",        "Intrusions blocked" },
    { "c1.counter_traces",            "Counter traces" },
    { "c1.backtraces_survived",       "Backtraces survived" },
    { "c1.raids",                     "Federal raids" },
    { "c1.repairs",                   "Gateway repairs" },
    { "c1.hardware_bought",           "Defence hardware bought" },
    { "c1.files_lost",                "Files lost to intruders" },
    { "c1.rivals_jailed",             "Rivals jailed" },
    { "c1.feuds_ended",               "Feuds ended" },
    { "c1.frames_cleared",            "Frame-ups cleared" },
    { "c1.strikes_taken",             "Strikes taken" },
    { "c1.signs_seen",                "Warning signs seen" },
    { "c3ai.orders",                  "Orders given to the AI" },
    { "c5.solved",                    "Puzzles solved" },
    { "c5.failures",                  "Puzzles failed" },
    { "c5.hints",                     "Hints used" },
    { "c5.fallbacks",                 "Puzzle fallbacks used" },
    { "c5.dump_analysed",             "Data dumps analysed" },
    { "c5.breach_perfect",            "Perfect breaches" },
    { "c6.tutorial_started",          "Tutorials started" },
    { "c6.tutorial_completed",        "Tutorials completed" },
    { "c6.tutorial_skipped",          "Tutorials skipped" },
    { "c6.manual_opened",             "Manual pages opened" },
    { "c6.lowered",                   "Difficulty lowered" },
    { "c6.agents_story",              "Story difficulty agents" },
    { "c6.agents_agent",              "Agent difficulty agents" },
    { "c6.agents_veteran",            "Veteran difficulty agents" },
    { "c6.agents_elite",              "Elite difficulty agents" },
    // ReImagined (E5): endgame goals
    { "c6.raised",                    "Difficulty raised" },
    { "e5.raised",                    "Agents who raised their difficulty" },
    { "e5.top10",                     "Reached the top 10" },
    { "e5.rank_one",                  "Reached #1 on the leaderboard" },
    { "e5.notable_overtaken",         "Notable agents overtaken" },
    { "e5.title_runner",              "Agents titled Runner" },
    { "e5.title_ghost",               "Agents titled Ghost" },
    { "e5.title_operator",            "Agents titled Operator" },
    { "e5.title_phantom",             "Agents titled Phantom" },
    { "e5.title_legend",              "Agents titled Legend" },
    { "e5.retired",                   "Agents retired" },
    { "e5.best_retired_score",        "Best rating at retirement" },
    { "e5.legacy_earned",             "Legacies earned" },
    { "e5.legacy_used",               "Legacies used" },
    { "e5.variant_burned",            "Burned agents" },
    { "e5.variant_nameless",          "Nameless agents" },
    { "e5.ending_burned",             "Endings as a Burned agent" },
    { "e5.ending_nameless",           "Endings as a Nameless agent" },
    { "c7.ransom_restored",           "Systems restored after ransom" },
    { "c7.ransom_traced",             "Ransom jobs traced" },
    { "c7x.leaks_published",          "Ransom leaks published" },
    { "c7x.data_sold",                "Stolen data sold" },
    { "c7x.marked_payments",          "Marked ransom payments" },
    { "c7x.ir_done",                  "Incident-response contracts done" },
    { "c7x.npc_attacks",              "Gang attacks seen" },
    { "c7x.bounties",                 "Bounties posted over ransomware" },
    { "c7.botnet_lost",               "Botnet nodes lost" },
    { "c7.implant_planted",           "Implants planted" },
    { "c7.implant_found",             "Implants found" },
    { "c7.implant_traced",            "Implants traced" },
    { "c7.implant_most_customers",    "Largest implant audience" },
    { "c8.laundered",                 "Credits laundered" },
    { "c8.tumbler_fees",              "Tumbler fees paid" },
    { "c8.tumbler_leads",             "Tumbler leads left" },
    { "c8.dirty_received",            "Dirty credits received" },
    { "c8.stuff_success",             "Credential stuffing successes" },
    { "c8.stuff_fail",                "Credential stuffing failures" },
    { "c8.exploits_bought",           "Zero-days bought" },
    { "c8.exploits_sold",             "Zero-days sold" },
    { "c8.exploits_used",             "Zero-days used" },
    { "c8.dbs_bought",                "Databases bought" },
    { "c8.dbs_sold",                  "Databases sold" },
    { "pentest.completed",            "White hat audits completed" },
    { "pentest.findings_found",       "Findings discovered" },
    { "pentest.findings_reported",    "Findings reported" },
    { "pentest.findings_withheld",    "Findings withheld" },
    { "pentest.undetected",           "Audits left undetected" },
    { "pentest.caught_hiding",        "Caught hiding findings" },
    { "corresp.replies",              "Contact replies" },
    { "corresp.calls_made",           "Calls made" },
    { "corresp.calls_received",       "Calls received" },
    { "b7.nightowl_visited", "Night Owl Exchange visits" },
    { "b7.halcyon_found", "HALCYON-7 visits" },
    { "b7.halcyon_entered", "HALCYON-7 logins" },
    { "b7.perihelion_opened", "Perihelion Cold Store logins" },
    { "b7.cafe_visited", "Terminal room visits" },
    { "b7.mabel_chats", "Chats with Mabel" },
    { "b7.pixelpalace_found", "Pixel Palace visits" },
    { "b7.pixelpalace_manager", "Pixel Palace manager logins" },
    { 0, 0 }
};

const char *RiStatsKnownLabel ( const char *key )
{
    for ( int i = 0; KNOWN [i].key; ++i ) if ( key && strcmp ( KNOWN [i].key, key ) == 0 ) return KNOWN [i].label;
    return 0;
}

std::string RiStatsFormatTime ( long long seconds )
{
    if ( seconds < 0 ) seconds = 0;
    char b [48];
    snprintf ( b, sizeof ( b ), "%lld:%02lld", seconds / 3600, ( seconds / 60 ) % 60 );
    return b;
}

static std::string Value ( const char *key, long long v )
{
    if ( strcmp ( key, "a10.seconds_played" ) == 0 ) return RiStatsFormatTime ( v );
    char b [32];
    snprintf ( b, sizeof ( b ), "%lld", v );
    return b;
}

void RiStatsBuildRows ( const std::map<std::string, long long> &stats, bool includezero, std::vector<RiStatRow> &rows )
{
    for ( int i = 0; KNOWN [i].key; ++i ) {
        std::map<std::string, long long>::const_iterator it = stats.find ( KNOWN [i].key );
        long long v = it == stats.end () ? 0 : it->second;
        if ( v == 0 && !includezero ) continue;
        RiStatRow r; r.label = KNOWN [i].label; r.value = Value ( KNOWN [i].key, v );
        rows.push_back ( r );
    }
    for ( std::map<std::string, long long>::const_iterator it = stats.begin (); it != stats.end (); ++it ) {
        if ( it->first.compare ( 0, 4, "ach." ) == 0 || RiStatsKnownLabel ( it->first.c_str () ) ) continue;
        if ( it->second == 0 && !includezero ) continue;
        RiStatRow r; r.label = it->first; r.value = Value ( it->first.c_str (), it->second );
        rows.push_back ( r );
    }
}
