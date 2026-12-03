#pragma once

#if defined(OMD_PROTOTYPE)

#include "AiOpponent.h"
#include "FighterState.h"

#include <string>
#include <vector>

namespace Game
{
    // TODO(OM): replace with a general scripted-scenario runner (declarative setups, inputs and expectations)
    // instead of this one hand-written scenario.

    // "--grab-test": a deterministic experiment on the gap between consecutive grabs. Scenario per job: the
    // first fighter grabs the second, the second is slammed, knocked down and gets up; then the first
    // fighter presses grab again `pressOffset` ticks after the second one is back on its feet, and the
    // second reacts `reaction` ticks after that grab begins, either by poking (a punch) or by jumping out
    // (then an aerial punch). Stage 1 sweeps the press timing against a victim that does nothing, to find
    // when a second grab starts to connect; stage 2 uses the earliest timing that connects and sweeps the
    // victim's reaction time. Results go to logs/grab_timing.txt.
    class GrabTimingRun
    {
    public:
        explicit GrabTimingRun(bool enabled);

        // A single scenario that repeats forever at normal speed with the full presentation, to watch it:
        // the second fighter pokes (or jumps out) `reaction` ticks after the second grab begins, which is
        // pressed `pressOffset` ticks after the get-up.
        static GrabTimingRun Demo(bool jump, int reaction, int pressOffset);
        bool IsDemo() const { return m_demo; }
        const std::string& LastOutcome() const { return m_lastOutcome; }

        bool Active() const { return m_enabled && m_jobIndex < m_jobs.size(); }

        // Inputs for this tick: out[0] for the grabber, out[1] for the second fighter.
        void Decide(const FighterState& grabber, const FighterState& victim, float grabberX, float victimX, AiIntent out[2]);

        // After the tick. True when the current job has ended (recorded); the caller then resets both
        // fighters for the next one (or finishes when Active() is false).
        bool EndOfTick(const FighterState& grabber, const FighterState& victim);

        std::string Report() const;

    private:
        enum class Response
        {
            None,
            Poke,
            Jump,
        };
        struct Job
        {
            Response response = Response::None;
            int reaction = 0;
            int pressOffset = 0;
        };
        struct Result
        {
            Job job;
            std::string outcome;
            int connectDelay = -1;
        };

        void StartJob();
        void BuildStageTwo();

        bool m_enabled = false;
        bool m_demo = false;
        std::string m_lastOutcome;
        int m_stage = 1;
        int m_optimalOffset = 0;
        std::vector<Job> m_jobs;
        size_t m_jobIndex = 0;
        std::vector<Result> m_results;

        // Per-job state.
        int m_tick = 0;
        bool m_firstGrabbed = false;
        int m_wakeTick = -1;
        std::string m_victimPreviousState;
        int m_secondStart = -1;
        bool m_secondGrabbed = false;
        int m_connectDelay = -1;
        bool m_grabberHit = false;
        bool m_victimJumped = false;
        int m_doneTick = -1;
    };
}

#endif // OMD_PROTOTYPE
