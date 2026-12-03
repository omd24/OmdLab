#if defined(OMD_PROTOTYPE)

#include "BatchRun.h"

#include "Engine/FixedTimestep.h"

#include <algorithm>
#include <cstdlib>
#include <cwchar>
#include <fstream>
#include <string>

namespace Game
{
    namespace
    {
        // Reads the integer or float following `flag`, or leaves `value` untouched.
        bool ReadNumber(const std::wstring& command, const wchar_t* flag, double& value)
        {
            const size_t at = command.find(flag);
            if (at == std::wstring::npos)
            {
                return false;
            }
            const size_t start = command.find_first_not_of(L" \t", at + std::wcslen(flag));
            if (start == std::wstring::npos)
            {
                return false;
            }
            value = _wtof(command.c_str() + start);
            return true;
        }
    }

    BatchOptions ParseBatchOptions(const wchar_t* commandLine)
    {
        BatchOptions options;
        const std::wstring command = commandLine != nullptr ? commandLine : L"";
        // Any of the --batch flags turns the run on.
        options.enabled = command.find(L"--batch") != std::wstring::npos;
        double value = 0.0;
        if (ReadNumber(command, L"--batch-seeds", value) && value >= 1.0)
        {
            options.seedCount = static_cast<uint32_t>(value);
        }
        if (ReadNumber(command, L"--batch-first-seed", value) && value >= 0.0)
        {
            options.firstSeed = static_cast<uint32_t>(value);
        }
        if (ReadNumber(command, L"--batch-seconds", value) && value >= 5.0)
        {
            options.maxFightSeconds = static_cast<float>(value);
        }
        if (ReadNumber(command, L"--batch-points", value) && value >= 1.0)
        {
            options.pointBudget = static_cast<int>(value);
        }
        if (ReadNumber(command, L"--batch-gap", value) && value > 0.0)
        {
            options.startGap = static_cast<float>(value);
        }
        const size_t pairAt = command.find(L"--batch-pair");
        if (pairAt != std::wstring::npos)
        {
            const size_t start = command.find_first_not_of(L" 	", pairAt + std::wcslen(L"--batch-pair"));
            const size_t end = start == std::wstring::npos ? std::wstring::npos : command.find_first_of(L" 	", start);
            const std::wstring pair = start == std::wstring::npos ? L"" : command.substr(start, end == std::wstring::npos ? end : end - start);
            const size_t comma = pair.find(L',');
            if (comma != std::wstring::npos)
            {
                for (size_t i = 0; i < pair.size(); ++i)
                {
                    if (i == comma || pair[i] <= 0 || pair[i] >= 128)
                    {
                        continue;
                    }
                    (i < comma ? options.firstPlan : options.secondPlan) += pair[i] == L'_' ? ' ' : static_cast<char>(pair[i]); // '_' stands for a space in a plan name.
                }
            }
        }
        return options;
    }

    BatchRun::BatchRun(const BatchOptions& options) : m_enabled(options.enabled), m_startGap(options.startGap)
    {
        m_maxFightTicks = static_cast<uint32_t>(options.maxFightSeconds / Engine::FixedTimestepAccumulator::kFixedDeltaSeconds);

        std::vector<GamePlan> plans = BuiltinGamePlans();
        if (options.pointBudget > 0)
        {
            const int n = options.pointBudget;
            const int third = n / 3;
            const int half = n / 2;
            plans.clear();
            plans.push_back(PlanFromPoints(n, 0, 0));
            plans.push_back(PlanFromPoints(0, n, 0));
            plans.push_back(PlanFromPoints(0, 0, n));
            plans.push_back(PlanFromPoints(third, third, n - 2 * third));
            plans.push_back(PlanFromPoints(half, n - half, 0));
            plans.push_back(PlanFromPoints(half, 0, n - half));
            plans.push_back(PlanFromPoints(0, half, n - half));
        }
        for (size_t first = 0; first < plans.size(); ++first)
        {
            for (size_t second = 0; second < plans.size(); ++second)
            {
                if ((!options.firstPlan.empty() && plans[first].name != options.firstPlan) ||
                    (!options.secondPlan.empty() && plans[second].name != options.secondPlan))
                {
                    continue;
                }
                for (uint32_t seed = 0; seed < options.seedCount; ++seed)
                {
                    BatchJob job;
                    job.side[0] = { plans[first].name, plans[first] };
                    job.side[1] = { plans[second].name, plans[second] };
                    job.seed = options.firstSeed + seed;
                    m_jobs.push_back(job);
                }
            }
        }
    }

    bool BatchRun::OnTick(const BatchObservation& observation, const Engine::StatTracker& stats)
    {
        if (!Active())
        {
            return false;
        }
        ++m_fightTicks;

        const bool anyKnockout = observation.knockedOut[0] || observation.knockedOut[1];
        if (!anyKnockout && m_fightTicks < m_maxFightTicks)
        {
            return false;
        }

        int winner = -1;
        if (anyKnockout)
        {
            if (observation.knockedOut[0] != observation.knockedOut[1])
            {
                winner = observation.knockedOut[0] ? 1 : 0;
            }
        }
        else if (observation.health[0] != observation.health[1])
        {
            winner = observation.health[0] > observation.health[1] ? 0 : 1;
        }

        const BatchJob& job = m_jobs[m_index];
        Engine::RunRecord record;
        record.actorLabels = { job.side[0].label, job.side[1].label };
        record.winner = winner;
        record.seed = job.seed;
        record.ticks = m_fightTicks;
        record.stats = stats.Snapshot();
        m_summary.Add(std::move(record));

        ++m_index;
        m_fightTicks = 0;
        return true;
    }

    std::string WriteBatchReports(const BatchRun& run)
    {
        const std::string report = run.Summary().FormatReport();
        std::ofstream("logs/batch_report.txt") << report;
        std::ofstream("logs/batch_runs.csv") << run.Summary().FormatCsv();
        return report;
    }
}

#endif // OMD_PROTOTYPE
