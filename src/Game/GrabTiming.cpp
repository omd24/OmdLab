#if defined(OMD_PROTOTYPE)

#include "GrabTiming.h"

#include <cmath>
#include <cstdio>

namespace Game
{
    GrabTimingRun::GrabTimingRun(bool enabled) : m_enabled(enabled)
    {
        // Stage 1: how soon after the get-up does a second grab connect against a victim that does nothing?
        for (int offset = 0; offset <= 60; offset += 2)
        {
            Job job;
            job.pressOffset = offset;
            m_jobs.push_back(job);
        }
        StartJob();
    }

    GrabTimingRun GrabTimingRun::Demo(bool jump, int reaction, int pressOffset)
    {
        GrabTimingRun run(false);
        run.m_enabled = true;
        run.m_demo = true;
        run.m_stage = 2;
        Job job;
        job.response = jump ? Response::Jump : Response::Poke;
        job.reaction = reaction;
        job.pressOffset = pressOffset;
        run.m_jobs.push_back(job);
        run.StartJob();
        return run;
    }

    void GrabTimingRun::BuildStageTwo()
    {
        m_stage = 2;
        m_optimalOffset = 0;
        for (const Result& result : m_results)
        {
            if (result.outcome == "GRABBED")
            {
                m_optimalOffset = result.job.pressOffset;
                break;
            }
        }
        for (int reaction = 4; reaction <= 34; reaction += 2)
        {
            for (const Response response : { Response::Poke, Response::Jump })
            {
                Job job;
                job.response = response;
                job.reaction = reaction;
                job.pressOffset = m_optimalOffset;
                m_jobs.push_back(job);
            }
        }
    }

    void GrabTimingRun::StartJob()
    {
        m_tick = 0;
        m_firstGrabbed = false;
        m_wakeTick = -1;
        m_victimPreviousState.clear();
        m_secondStart = -1;
        m_secondGrabbed = false;
        m_connectDelay = -1;
        m_grabberHit = false;
        m_victimJumped = false;
        m_doneTick = -1;
    }

    void GrabTimingRun::Decide(const FighterState& grabber, const FighterState&, float grabberX, float victimX, AiIntent out[2])
    {
        out[0] = AiIntent{};
        out[1] = AiIntent{};
        if (!Active())
        {
            return;
        }
        const Job& job = m_jobs[m_jobIndex];

        if (m_tick == 2)
        {
            out[0].grab = true; // The first grab.
        }
        // While the first victim is down, the grabber walks up to it again.
        if (m_firstGrabbed && m_wakeTick < 0 && grabber.currentState == "Idle")
        {
            const float dx = victimX - grabberX;
            if (std::fabs(dx) > 0.9f)
            {
                out[0].axis = dx > 0.0f ? 1.0f : -1.0f;
            }
        }
        if (m_wakeTick >= 0 && m_tick == m_wakeTick + job.pressOffset)
        {
            out[0].grab = true; // The second grab.
        }
        if (m_secondStart >= 0 && job.response != Response::None)
        {
            if (m_tick == m_secondStart + job.reaction)
            {
                if (job.response == Response::Poke)
                {
                    out[1].punch = true;
                }
                else
                {
                    out[1].jump = true;
                    out[1].axis = grabberX > victimX ? 1.0f : -1.0f; // Jumps toward the grabber.
                }
            }
            if (job.response == Response::Jump)
            {
                const int sincePress = m_tick - (m_secondStart + job.reaction);
                // An aerial strike on the way down, then ground strikes once it has landed.
                if (sincePress == 19 || sincePress == 40 || sincePress == 44 || sincePress == 48)
                {
                    out[1].punch = true;
                }
            }
        }
    }

    bool GrabTimingRun::EndOfTick(const FighterState& grabber, const FighterState& victim)
    {
        if (!Active())
        {
            return false;
        }
        const Job& job = m_jobs[m_jobIndex];

        if (victim.currentState == "Grabbed")
        {
            if (!m_firstGrabbed)
            {
                m_firstGrabbed = true;
            }
            else if (m_wakeTick >= 0 && !m_secondGrabbed)
            {
                m_secondGrabbed = true;
                m_connectDelay = m_secondStart >= 0 ? m_tick - m_secondStart : -1;
                m_doneTick = m_tick + (m_demo ? 120 : 8);
            }
        }
        if (m_firstGrabbed && m_wakeTick < 0 && victim.currentState == "Idle" && m_victimPreviousState == "GetUp")
        {
            m_wakeTick = m_tick;
        }
        m_victimPreviousState = victim.currentState;

        if (m_wakeTick >= 0 && m_secondStart < 0 && m_tick > m_wakeTick && grabber.currentState == "Attack" && grabber.activeMoveId == "grab")
        {
            m_secondStart = m_tick;
        }
        if (m_secondStart >= 0)
        {
            if (grabber.currentState == "HitStun" && !m_grabberHit)
            {
                m_grabberHit = true;
                m_doneTick = m_tick + (m_demo ? 90 : 25);
            }
            if (victim.currentState == "Jump")
            {
                m_victimJumped = true;
            }
        }
        if (m_doneTick < 0 && m_wakeTick >= 0 && m_tick > m_wakeTick + job.pressOffset + 170)
        {
            m_doneTick = m_tick;
        }
        if (m_doneTick < 0 && m_tick > 1200)
        {
            m_doneTick = m_tick; // Safety: the scenario never reached the second grab.
        }

        ++m_tick;
        if (m_doneTick < 0 || m_tick <= m_doneTick)
        {
            return false;
        }

        Result result;
        result.job = job;
        result.connectDelay = m_connectDelay;
        if (m_wakeTick < 0)
        {
            result.outcome = "SETUP_FAILED";
        }
        else if (m_secondGrabbed)
        {
            result.outcome = "GRABBED";
        }
        else if (m_grabberHit)
        {
            result.outcome = "HIT_GRABBER";
        }
        else if (m_victimJumped)
        {
            result.outcome = "ESCAPED";
        }
        else
        {
            result.outcome = "WHIFFED";
        }
        m_lastOutcome = result.outcome;
        if (m_demo)
        {
            StartJob(); // Watching: the same scenario again.
            return true;
        }
        m_results.push_back(result);

        ++m_jobIndex;
        if (m_jobIndex >= m_jobs.size() && m_stage == 1)
        {
            BuildStageTwo();
        }
        StartJob();
        return true;
    }

    std::string GrabTimingRun::Report() const
    {
        std::string out;
        char line[240];
        out += "Second grab after the get-up: how soon does it connect against a victim that does nothing?\n";
        out += "(press offset = ticks after the victim is back to Idle; immunity currently blocks throws for the first part)\n";
        for (const Result& r : m_results)
        {
            if (r.job.response != Response::None)
            {
                continue;
            }
            std::snprintf(line, sizeof(line), "  press +%2d: %-12s%s", r.job.pressOffset, r.outcome.c_str(),
                          r.connectDelay >= 0 ? ("  (connected " + std::to_string(r.connectDelay) + " ticks after the grab began)").c_str() : "");
            out += line;
            out += "\n";
        }
        std::snprintf(line, sizeof(line), "\nEarliest press that connects: +%d ticks after the get-up.\n", m_optimalOffset);
        out += line;
        out += "\nVictim reaction time (ticks after the grab begins) against a grab pressed at that timing:\n";
        out += "  reaction   poke              jump out (+ aerial punch)\n";
        for (int reaction = 4; reaction <= 34; reaction += 2)
        {
            std::string poke = "-";
            std::string jump = "-";
            for (const Result& r : m_results)
            {
                if (r.job.reaction == reaction && r.job.response == Response::Poke)
                {
                    poke = r.outcome;
                }
                if (r.job.reaction == reaction && r.job.response == Response::Jump)
                {
                    jump = r.outcome;
                }
            }
            std::snprintf(line, sizeof(line), "  %4d      %-16s  %s\n", reaction, poke.c_str(), jump.c_str());
            out += line;
        }
        out += "\nGRABBED = caught again; HIT_GRABBER = the victim's strike landed on the grabber; ESCAPED = jumped out, the\n";
        out += "grab whiffed but no strike landed; WHIFFED = the victim did nothing and the grab still missed.\n";
        return out;
    }
}

#endif // OMD_PROTOTYPE
