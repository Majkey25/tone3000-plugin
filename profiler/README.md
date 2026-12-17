# Which callback missed its deadline?

[Original report](main.txt) · [Updated report](updated.txt) · [Sample input](switch.csv) · [PR #398](https://github.com/tone-3000/tone3000-plugin/pull/398)

All three callbacks process **64 frames**. The second runs at twice the sample rate. Its 900 µs processing time would fit at 48 kHz, but at 96 kHz only 666.7 µs are available. The old report shows one missed deadline under a single 1,333.3 µs heading. The new report identifies which group missed it and keeps its stage timings together.

| Callback | Rate | Time available | Time taken | Result |
| ---: | ---: | ---: | ---: | --- |
| 1 | 48 kHz | 1,333,333 ns | 1,333,333 ns | On time |
| 2 | 96 kHz | 666,666 ns | 900,000 ns | Missed |
| 3 | 48 kHz | 1,333,333 ns | 1,000,000 ns | On time |

An additional local stress test at `a0a2abe` shuffled 162,500 records from 50,000 synthetic callbacks. It used eight frame counts, five sample rates and durations on the deadline and one nanosecond to either side. Each of the 40 groups matched the independently computed block count, misses, longest duration and stage totals.

## Reproduce

Download [switch.csv](switch.csv) to the root of a source checkout and run `python -B script/profile-report.py switch.csv`. The two text files above contain the command output from [main at 39e0060](https://github.com/tone-3000/tone3000-plugin/blob/39e00606870ef0532c8020a029fde9e1d922106f/script/profile-report.py) and [the patch at a0a2abe](https://github.com/Majkey25/tone3000-plugin/blob/a0a2abead7d19483ee99c2319e2c04633c888dbf/script/profile-report.py).

The input comes from the first [regression test](https://github.com/Majkey25/tone3000-plugin/blob/a0a2abead7d19483ee99c2319e2c04633c888dbf/script/test_profile_report.py). These are constructed timings for testing the offline report. They say nothing about the speed of a particular NAM model or computer.
