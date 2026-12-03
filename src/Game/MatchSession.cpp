#if defined(OMD_PROTOTYPE)

#include "MatchSession.h"

#include "FightStats.h"

#include <algorithm>
#include <cstdio>
#include <imgui.h>

namespace Game
{
    namespace
    {
        const char* const kAxisNames[3] = { "Aggression", "Zoning", "Grappling" };

        uint32_t NextRandom(uint32_t& state)
        {
            state = state * 1664525u + 1013904223u;
            return state >> 8;
        }
    }

    void MatchSession::OpenSetup()
    {
        m_phase = Phase::Setup;
        m_round = 0;
        m_wins[0] = m_wins[1] = 0;
        m_rounds.clear();
        m_tweakUsed = false;
        ClampSetup();
    }

    void MatchSession::ClampSetup()
    {
        setupAggression = std::max(0, setupAggression);
        setupZoning = std::max(0, setupZoning);
        setupGrappling = std::max(0, setupGrappling);
        for (int* axis : { &setupGrappling, &setupZoning, &setupAggression })
        {
            const int excess = -SetupUnassigned();
            if (excess > 0)
            {
                *axis -= std::min(*axis, excess);
            }
        }
    }

    void MatchSession::Close()
    {
        m_phase = Phase::Off;
    }

    void MatchSession::RebuildPlans()
    {
        m_plan[0] = PlanFromPoints(m_points[0][0], m_points[0][1], m_points[0][2]);
        m_plan[1] = PlanFromPoints(m_points[1][0], m_points[1][1], m_points[1][2]);
    }

    void MatchSession::BeginMatch()
    {
        m_points[0][0] = setupAggression;
        m_points[0][1] = setupZoning;
        m_points[0][2] = setupGrappling;

        // The hidden opponent: the same budget spread by the seed, one point at a time.
        uint32_t state = seed * 2246822519u + 3266489917u;
        m_points[1][0] = m_points[1][1] = m_points[1][2] = 0;
        for (int point = 0; point < budget; ++point)
        {
            ++m_points[1][NextRandom(state) % 3u];
        }

        m_wins[0] = m_wins[1] = 0;
        m_rounds.clear();
        m_round = 1;
        m_tweakUsed = false;
        RebuildPlans();
        m_phase = Phase::Fighting;
    }

    int MatchSession::MatchWinner() const
    {
        if (m_wins[0] >= kRoundsToWin)
        {
            return 0;
        }
        if (m_wins[1] >= kRoundsToWin)
        {
            return 1;
        }
        return -1;
    }

    void MatchSession::OnRoundEnd(int winner, Engine::StatSnapshot stats, uint32_t ticks)
    {
        RoundRecord record;
        record.winner = winner;
        record.ticks = ticks;
        for (int axis = 0; axis < 3; ++axis)
        {
            record.playerPoints[axis] = m_points[0][axis];
        }
        record.stats = std::move(stats);
        m_rounds.push_back(std::move(record));
        ++m_wins[winner];
        m_tweakUsed = false;
        m_phase = (MatchWinner() >= 0 || m_round >= kMaxRounds) ? Phase::MatchOver : Phase::Adjust;
    }

    bool MatchSession::MoveOnePoint(int from, int to)
    {
        if (m_phase != Phase::Adjust || m_tweakUsed || from == to || from < 0 || from > 2 || to < 0 || to > 2 || m_points[0][from] <= 0)
        {
            return false;
        }
        --m_points[0][from];
        ++m_points[0][to];
        m_tweakUsed = true;
        RebuildPlans();
        return true;
    }

    void MatchSession::StartNextRound()
    {
        if (m_phase == Phase::Adjust)
        {
            ++m_round;
            m_phase = Phase::Fighting;
        }
    }

    Engine::StatSnapshot MatchSession::Totals() const
    {
        Engine::StatSnapshot totals;
        if (m_rounds.empty())
        {
            return totals;
        }
        totals = m_rounds.front().stats;
        for (size_t i = 1; i < m_rounds.size(); ++i)
        {
            for (size_t v = 0; v < totals.values.size() && v < m_rounds[i].stats.values.size(); ++v)
            {
                totals.values[v] += m_rounds[i].stats.values[v];
            }
        }
        return totals;
    }

    std::vector<std::string> MatchSession::Insights() const
    {
        const Engine::StatSnapshot t = Totals();
        const auto you = [&](FightStats::Stat s) { return t.Get(0, s); };
        const auto opp = [&](FightStats::Stat s) { return t.Get(1, s); };
        const bool won = MatchWinner() == 0;

        struct Insight
        {
            double score;
            std::string text;
        };
        std::vector<Insight> items;
        char buffer[200];
        const auto add = [&](double score, const char* format, double a = 0.0, double b = 0.0)
        {
            std::snprintf(buffer, sizeof(buffer), format, a, b);
            items.push_back({ score, buffer });
        };

        if (won)
        {
            if (you(FightStats::Counters) >= 3)
                add(you(FightStats::Counters), "You landed %.0f counter hits: the opponent kept walking, running or attacking into you.", you(FightStats::Counters));
            if (you(FightStats::Punishes) >= 2)
                add(you(FightStats::Punishes) * 1.5, "You punished %.0f of the opponent's attacks while they were open.", you(FightStats::Punishes));
            if (you(FightStats::PerfectBlocks) >= 2)
                add(you(FightStats::PerfectBlocks) * 1.5, "%.0f perfect blocks: no chip damage and the attacker was left open.", you(FightStats::PerfectBlocks));
            if (you(FightStats::FireballHits) >= 3)
                add(you(FightStats::FireballHits), "%.0f fireballs landed and kept the opponent at a distance.", you(FightStats::FireballHits));
            if (opp(FightStats::HitsBlocked) + opp(FightStats::HitsLanded) > 0 &&
                opp(FightStats::HitsBlocked) / (opp(FightStats::HitsBlocked) + opp(FightStats::HitsLanded)) > 0.6)
                add(5.0, "%.0f%% of the opponent's strikes were blocked.", 100.0 * opp(FightStats::HitsBlocked) / (opp(FightStats::HitsBlocked) + opp(FightStats::HitsLanded)));
        }
        else
        {
            if (opp(FightStats::Counters) >= 3)
                add(opp(FightStats::Counters), "The opponent landed %.0f counter hits: you were caught running in, jumping or attacking into their moves.", opp(FightStats::Counters));
            if (opp(FightStats::Punishes) >= 2)
                add(opp(FightStats::Punishes) * 1.5, "You were punished %.0f times: attacks that left you open.", opp(FightStats::Punishes));
            if (opp(FightStats::PerfectBlocks) >= 2)
                add(opp(FightStats::PerfectBlocks) * 1.5, "The opponent perfect-blocked %.0f of your attacks: no chip damage and you were left open.", opp(FightStats::PerfectBlocks));
            if (opp(FightStats::FireballHits) >= 3)
                add(opp(FightStats::FireballHits), "%.0f fireballs hit you: guard, jump or perfect-block them.", opp(FightStats::FireballHits));
            if (you(FightStats::HitsBlocked) + you(FightStats::HitsLanded) > 0 &&
                you(FightStats::HitsBlocked) / (you(FightStats::HitsBlocked) + you(FightStats::HitsLanded)) > 0.6)
                add(5.0, "%.0f%% of your strikes were blocked: strings into a guard only chip.", 100.0 * you(FightStats::HitsBlocked) / (you(FightStats::HitsBlocked) + you(FightStats::HitsLanded)));
            if (opp(FightStats::ChipDamage) >= 15)
                add(opp(FightStats::ChipDamage) * 0.3, "%.0f health was lost to chip damage while guarding.", opp(FightStats::ChipDamage));
            if (opp(FightStats::AttacksStarted) > 1.5 * std::max(1.0, you(FightStats::AttacksStarted)))
                add(4.0, "The opponent attacked far more often (%.0f attacks against your %.0f).", opp(FightStats::AttacksStarted), you(FightStats::AttacksStarted));
        }
        std::sort(items.begin(), items.end(), [](const Insight& a, const Insight& b) { return a.score > b.score; });

        std::vector<std::string> lines;
        for (size_t i = 0; i < items.size() && i < 3; ++i)
        {
            lines.push_back(items[i].text);
        }
        std::snprintf(buffer, sizeof(buffer), "Damage dealt: you %.0f, opponent %.0f.", you(FightStats::DamageDealt), opp(FightStats::DamageDealt));
        lines.push_back(buffer);
        if (items.empty())
        {
            lines.push_back(won ? "A close match without a clear deciding factor." : "A close match without a clear deciding factor: no single stat stands out.");
        }
        return lines;
    }

    namespace
    {
        // Centred horizontally and anchored near the top, so a tall window (the stats tables) grows
        // downward and its buttons stay on screen even in a small window.
        void CenterNextWindow()
        {
            const ImVec2 screen = ImGui::GetIO().DisplaySize;
            ImGui::SetNextWindowPos(ImVec2(screen.x * 0.5f, screen.y * 0.03f), ImGuiCond_Always, ImVec2(0.5f, 0.0f));
        }

        constexpr ImGuiWindowFlags kWindowFlags = ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoCollapse;

        void BuildText(const MatchSession& session, int side, char* out, size_t size)
        {
            const GamePlan& plan = session.Plan(side);
            std::snprintf(out, size, "Aggression %d   Zoning %d   Grappling %d", plan.points[0], plan.points[1], plan.points[2]);
        }

        void StatsTable(const char* id, const Engine::StatSnapshot& stats)
        {
            if (stats.names.empty())
            {
                return;
            }
            if (ImGui::BeginTable(id, 3, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg))
            {
                ImGui::TableSetupColumn("");
                ImGui::TableSetupColumn("You");
                ImGui::TableSetupColumn("Opponent");
                ImGui::TableHeadersRow();
                for (size_t stat = 0; stat < stats.names.size(); ++stat)
                {
                    ImGui::TableNextRow();
                    ImGui::TableNextColumn();
                    ImGui::TextUnformatted(stats.names[stat].c_str());
                    ImGui::TableNextColumn();
                    ImGui::Text("%.0f", stats.Get(0, static_cast<Engine::StatId>(stat)));
                    ImGui::TableNextColumn();
                    ImGui::Text("%.0f", stats.Get(1, static_cast<Engine::StatId>(stat)));
                }
                ImGui::EndTable();
            }
        }
    }

    MatchUiAction DrawMatchUi(MatchSession& session)
    {
        MatchUiAction action = MatchUiAction::None;
        char text[160];
        switch (session.GetPhase())
        {
        case MatchSession::Phase::Setup:
        {
            CenterNextWindow();
            ImGui::Begin("Match setup", nullptr, kWindowFlags);
            ImGui::TextUnformatted("Best of three. Build your fighter; the opponent's build is hidden until the end.");
            if (ImGui::InputInt("Point budget", &session.budget, 1, 1))
            {
                session.budget = std::clamp(session.budget, 3, 10);
            }
            session.ClampSetup();
            ImGui::Separator();
            // One row per axis: name, value, and buttons to take a point from / give a point to the
            // unassigned pool.
            struct Row
            {
                const char* name;
                int* value;
                const char* hint;
            };
            const Row rows[3] = { { "Aggression", &session.setupAggression, "run in, strings" },
                                  { "Zoning", &session.setupZoning, "fireballs, smoke, guard, perfect blocks" },
                                  { "Grappling", &session.setupGrappling, "guard, close in, throw" } };
            for (int i = 0; i < 3; ++i)
            {
                ImGui::PushID(i);
                ImGui::AlignTextToFramePadding(); // Text lines up with the buttons beside it.
                ImGui::Text("%-11s", rows[i].name);
                ImGui::SameLine();
                ImGui::BeginDisabled(*rows[i].value <= 0);
                if (ImGui::Button("-"))
                {
                    --*rows[i].value;
                }
                ImGui::EndDisabled();
                ImGui::SameLine();
                ImGui::AlignTextToFramePadding();
                ImGui::Text("%2d", *rows[i].value);
                ImGui::SameLine();
                ImGui::BeginDisabled(session.SetupUnassigned() <= 0);
                if (ImGui::Button("+"))
                {
                    ++*rows[i].value;
                }
                ImGui::EndDisabled();
                ImGui::SameLine();
                ImGui::AlignTextToFramePadding();
                ImGui::TextDisabled("%s", rows[i].hint);
                ImGui::PopID();
            }
            ImGui::Text("Points left to assign: %d", session.SetupUnassigned());
            ImGui::Separator();
            int seedValue = static_cast<int>(session.seed);
            if (ImGui::InputInt("Opponent seed", &seedValue))
            {
                session.seed = static_cast<uint32_t>(std::max(0, seedValue));
            }
            ImGui::BeginDisabled(session.SetupUnassigned() != 0);
            if (ImGui::Button("Start match"))
            {
                session.BeginMatch();
                action = MatchUiAction::StartRound;
            }
            ImGui::EndDisabled();
            ImGui::SameLine();
            if (ImGui::Button("Cancel"))
            {
                action = MatchUiAction::CloseMatch;
            }
            ImGui::End();
            break;
        }
        case MatchSession::Phase::Adjust:
        {
            const MatchSession::RoundRecord& last = session.Rounds().back();
            CenterNextWindow();
            std::snprintf(text, sizeof(text), "Round %d - %s", session.Round(), last.winner == 0 ? "you won" : "you lost");
            ImGui::Begin("Round result", nullptr, kWindowFlags);
            ImGui::Text("%s   (score %d - %d, %.0f s)", text, session.Wins(0), session.Wins(1), static_cast<double>(last.ticks) / 60.0);
            ImGui::TextUnformatted("What you saw this round:");
            StatsTable("roundStats", last.stats);
            BuildText(session, 0, text, sizeof(text));
            ImGui::Separator();
            ImGui::Text("Your build: %s", text);
            ImGui::TextUnformatted(session.TweakUsed() ? "Moved one point." : "You may move one point to another axis:");
            ImGui::BeginDisabled(session.TweakUsed());
            for (int from = 0; from < 3; ++from)
            {
                for (int to = 0; to < 3; ++to)
                {
                    if (from == to)
                    {
                        continue;
                    }
                    std::snprintf(text, sizeof(text), "%s -> %s##move%d%d", kAxisNames[from], kAxisNames[to], from, to);
                    ImGui::BeginDisabled(session.PlayerPoints(from) <= 0);
                    if (ImGui::Button(text))
                    {
                        session.MoveOnePoint(from, to);
                    }
                    ImGui::EndDisabled();
                    if (to != (from == 2 ? 1 : 2))
                    {
                        ImGui::SameLine();
                    }
                }
                ImGui::NewLine();
            }
            ImGui::EndDisabled();
            std::snprintf(text, sizeof(text), "Start round %d", session.Round() + 1);
            if (ImGui::Button(text))
            {
                action = MatchUiAction::StartRound;
            }
            ImGui::End();
            break;
        }
        case MatchSession::Phase::MatchOver:
        {
            CenterNextWindow();
            ImGui::Begin("Match result", nullptr, kWindowFlags);
            ImGui::Text("%s   (rounds %d - %d)", session.MatchWinner() == 0 ? "YOU WIN" : "YOU LOSE", session.Wins(0), session.Wins(1));
            BuildText(session, 0, text, sizeof(text));
            ImGui::Text("Your final build:     %s", text);
            BuildText(session, 1, text, sizeof(text));
            ImGui::Text("The opponent's build: %s", text);
            ImGui::Separator();
            ImGui::TextUnformatted("Match totals:");
            StatsTable("matchStats", session.Totals());
            ImGui::Separator();
            ImGui::TextUnformatted("What decided it:");
            for (const std::string& line : session.Insights())
            {
                ImGui::BulletText("%s", line.c_str());
            }
            ImGui::Separator();
            if (ImGui::Button("New match"))
            {
                action = MatchUiAction::NewMatch;
            }
            ImGui::SameLine();
            if (ImGui::Button("Close"))
            {
                action = MatchUiAction::CloseMatch;
            }
            ImGui::End();
            break;
        }
        default:
            break;
        }
        return action;
    }

    void DrawMatchBanner(const MatchSession& session)
    {
        if (session.GetPhase() != MatchSession::Phase::Fighting)
        {
            return;
        }
        const ImVec2 screen = ImGui::GetIO().DisplaySize;
        if (screen.x <= 0.0f || screen.y <= 0.0f)
        {
            return;
        }
        char line[160];
        char build[120];
        BuildText(session, 0, build, sizeof(build));
        std::snprintf(line, sizeof(line), "ROUND %d    YOU %d - %d OPPONENT    %s", session.Round(), session.Wins(0), session.Wins(1), build);
        ImDrawList* list = ImGui::GetBackgroundDrawList();
        const float size = 18.0f * screen.y / 720.0f;
        ImFont* font = ImGui::GetFont();
        const ImVec2 extent = font->CalcTextSizeA(size, 10000.0f, 0.0f, line);
        const ImVec2 position((screen.x - extent.x) * 0.5f, screen.y * 0.105f);
        list->AddText(font, size, ImVec2(position.x + 1.5f, position.y + 1.5f), IM_COL32(0, 0, 0, 255), line);
        list->AddText(font, size, position, IM_COL32(240, 225, 200, 255), line);
    }
}

#endif // OMD_PROTOTYPE
