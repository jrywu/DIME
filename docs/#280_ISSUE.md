# Issue 280: a picked word is lost during a long write to lime.db

## Problem

DIME 2 writes learning in the background.
`store()` in `src/SmartSelection.h` tries a busy write again for about 10 s.
Then it returns `false`.
`save()` ignored this result, and the job was already off the queue.
The pick was lost without a message.

A restore of a LIME package merges learning and tables in one write transaction.
It does not change the data generation.
So a pick that DIME cannot write during the merge is still valid after the merge.

## Cause

The queue removed a job before the write.
No code put the job back after a failure.

## Fix

The change is in `src/SmartSelection.h`.

- One background worker writes the jobs in the order of the picks. Before, each pick started its own thread pool callback.
- A job that cannot be written goes back to the front of the queue. The worker tries it again.
- A job has no time limit. Only the generation check drops a job that cannot be written.
- A job with an old generation is still dropped. A restore of a DIME package changes the generation.
- The typing thread only adds the job to the queue. The queue lock is not held during a write.

These writes use the queue: learned words, learned pairs, and next words (`聯想字`).
The order of tables and candidates does not change.
No word is filtered.

## Queue bound

The queue holds 1000 waiting jobs.
A bound is necessary because jobs have no time limit.
While the database cannot be written, each pick adds a job.
Without a bound, the memory of the application would increase for as long as this condition continues.
The bound is only memory protection.

## Limits

| Case | Result |
| --- | --- |
| The process ends while jobs wait | The jobs are lost. They are only in memory. |
| The queue holds 1000 waiting jobs and a new pick arrives | DIME drops the oldest waiting job. One more job can be in progress. |
| The database stays read-only, damaged, or on a full disk | The worker tries again until the process ends. Later picks wait behind the first job. |

The store functions do not report why a write failed.
So DIME cannot tell a busy database from a permanent fault.

The worker keeps the DLL loaded until the queue is empty.

A composition that cannot read the database from its start has no data generation.
DIME does not learn from it.
This behavior did not change.

## Tested revision

Commit `379ada55356bc6a0df1af9094041c227bd4c765c` plus the uncommitted changes of this fix.
lime-core is at the pinned commit `53f9eacc52b508f786b52e19d0eae42f744b4881`.

## Test evidence

The new test is `CommonDatabaseTest::LateLearningIsKeptDuringALongWrite`.
It holds the write lock for 15 s, which is longer than one call of `store()` tries.
Then it checks that both picks are written.

### The new test

The test ran alone on the PC (x64 Release, `vstest.console.exe` with `/Tests:LateLearningIsKeptDuringALongWrite`).

| Source | Result |
| --- | --- |
| With the fix | Passed |
| With the line `queue.retry(std::move(job));` removed | Failed at the check of the two picks |
| With the line put back | Passed |

The removed line gives the behavior before the fix: a failed job is dropped.

Before the run, the load-time code of the Release test DLL was checked.
It creates no window and calls no TSF or DIME UI code:

- The only module initializer is compiled in Debug builds.
- `CommonDatabaseTest` has no class or method setup.
- The static initializers set `CConfig` data, an empty pointer in `DayiTwoCodeTest`, and ATL and STL base objects.
- The test DLL does not contain `DllMain.cpp`.

### Other cases

A temporary windowless console program used the real `SmartSelection.h`, lime-core, and a temporary profile (x64, Release options).
It is not in the repository.
It ran before the 1 hour limit of the first version of this fix was removed.
The limit had no effect in these short cases.

| Case | Before the fix | After the fix |
| --- | --- | --- |
| `BEGIN IMMEDIATE` held for 15 s, 2 picks | 1 written | 2 written |
| `BEGIN EXCLUSIVE` held for 15 s, 2 picks | 0 written | 2 written |
| Generation changed while 1 pick waited | 0 written | 0 written |
| 1100 picks while the database was locked | Not run | 1001 written: the job in progress and the newest 1000 |

The time to add 2 picks was below the timer resolution (0 ms).

These builds passed: `DIMETests` (x64 Release) and `DIMESettings` (Win32 Release).

## Not verified

- The other tests in `DIMETests`, which include the other learning tests.
- A real restore of a LIME package, and the time that it takes.
- The old C++ engine (`DimeRustSession=false`).
- ARM64 and ARM64EC builds.

## Other writes with a similar fault

The emoji use count (`Write()` in `src/Emoji.cpp`) tries a busy write a few times and then drops it.
Its busy timeout is 1 s for each try, so a long write also loses the count.
This fix does not change it.

A phrase that the user marks (`addPhrase`) is written on the typing thread.
If the write fails, DIME sounds a warning, so the user can try again.
