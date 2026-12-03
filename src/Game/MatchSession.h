#pragma once

#if defined(OMD_PROTOTYPE)

#include "AiOpponent.h"
#include "Engine/StatTracker.h"

#include <cstdint>
#include <string>
#include <vector>

namespace Game
{
    // TODO(OM): replace with the real match flow and menus drawn by the UI renderer (this uses
    // plain ImGui windows), and with data-driven builds, opponents and progression.

    // A best-of-three match between two AI-driven fighters built from point allocations. The
    // first fighter ("you") is set up by the player and may move one point between rounds; the
    // second ("opponent") is rolled from the seed and stays hidden until the match is over.
    class MatchSession
    {
    public:
        enum class Phase
        {
            Off,
            Setup,     // The player chooses a point budget and an allocation.
            Fighting,
            Adjust,    // Between rounds: look at the round, optionally move one point.
            MatchOver, // Table, opponent revealed, insights.
        };

        struct RoundRecord
        {
            int winner = 0; // Fighter index.
            uint32_t ticks = 0;
            int playerPoints[3] = { 0, 0, 0 };
            Engine::StatSnapshot stats;
        };

        static constexpr int kRoundsToWin = 2;
        static constexpr int kMaxRounds = 3;

        bool Active() const { return m_phase != Phase::Off; }
        Phase GetPhase() const { return m_phase; }
        // Neutral input for both fighters while a screen is up.
        bool HoldsFighters() const { return m_phase != Phase::Off && m_phase != Phase::Fighting; }

        void OpenSetup();
        void Close();

        // Setup values (edited by the UI).
        int budget = 3;
        int setupAggression = 3;
        int setupZoning = 0;
        int setupGrappling = 0;
        // Points of the budget not yet assigned to an axis (a match needs this to be 0).
        int SetupUnassigned() const { return budget - setupAggression - setupZoning - setupGrappling; }
        // Keeps the allocation within the budget (after the budget changes): removes points from
        // grappling first, then zoning and aggression.
        void ClampSetup();
        uint32_t seed = 1;

        // Setup -> Fighting round 1: builds both plans (the opponent from the seed).
        void BeginMatch();

        const GamePlan& Plan(int side) const { return m_plan[side]; }
        int Round() const { return m_round; }
        int Wins(int side) const { return m_wins[side]; }
        int MatchWinner() const;
        uint32_t RoundSeed() const { return seed * 977u + static_cast<uint32_t>(m_round) * 131u; }

        // Fighting -> Adjust (or MatchOver once someone has two wins).
        void OnRoundEnd(int winner, Engine::StatSnapshot stats, uint32_t ticks);

        // Adjust: move one point of the player's build from one axis to another (0 aggression,
        // 1 zoning, 2 grappling). Allowed once per break, and only from an axis that has points.
        bool MoveOnePoint(int from, int to);
        bool TweakUsed() const { return m_tweakUsed; }
        int PlayerPoints(int axis) const { return m_points[0][axis]; }

        // Adjust -> Fighting (the next round).
        void StartNextRound();

        const std::vector<RoundRecord>& Rounds() const { return m_rounds; }
        Engine::StatSnapshot Totals() const;
        // A few sentences about what decided the match, from the player's side.
        std::vector<std::string> Insights() const;

    private:
        void RebuildPlans();

        Phase m_phase = Phase::Off;
        int m_round = 0;
        int m_wins[2] = { 0, 0 };
        int m_points[2][3] = { { 0, 0, 0 }, { 0, 0, 0 } };
        bool m_tweakUsed = false;
        GamePlan m_plan[2];
        std::vector<RoundRecord> m_rounds;
    };

    enum class MatchUiAction
    {
        None,
        StartRound, // Setup confirmed, or the next round after an Adjust.
        CloseMatch,
        NewMatch,
    };

    // The windows for the current phase; returns what the player chose this frame.
    MatchUiAction DrawMatchUi(MatchSession& session);

    // A small line during fights: round number, score and the player's build.
    void DrawMatchBanner(const MatchSession& session);
}

#endif // OMD_PROTOTYPE
