# Processor measurements

The embedded Processors page samples the Amiga Exec CPU. Metrics... opens a
measurement-source panel; Hide metrics returns that space to the task list.
The panel starts hidden. It does not query or enable ZZ9000 computation.

| Display | Source and meaning | Limitation |
| --- | --- | --- |
| CPU model | Exec AttnFlags identifies 68060 | TF4060 is configured, not independently detected; MHz and temperature unavailable |
| CPU percentage | VBlank interrupt observations of Exec ThisTask | Statistical estimate, not CPU time; short tasks and missed interrupts can be missed |
| Observed span | Samples divided by Exec VBlankFrequency | Not elapsed wall time; no samples or unknown rate displays N/A |
| Busy / idle | Classification of sampled task state | Zero samples display N/A, never a measured 0% |
| Unassigned | Samples not matched to the bounded current task list | Includes departed tasks and hash collisions |
| Task state / priority | Exec Task fields | Instantaneous values; addresses are not Unix PIDs |
| Stack capacity | tc_SPUpper minus tc_SPLower | Not stack use or a high-water mark |
| Tracked bytes | Sum of task tc_MemEntry lengths | Partial allocations, not complete heap or RSS; + means clipped |
| Received / waiting signals | tc_SigRecvd and tc_SigWait | Hex bit masks, not message counts or dependency lists |
| Chip / Fast free and total | AvailMem calls in task context | Snapshots can change between calls; not per-process totals |
| Service dependencies | Explicit services.txt required ports | No inferred OS dependency graph |
| ARM load / heap | No supported interface used by this build | Unavailable; shared board RAM does not establish ARM heap or workload |

The refresh target is one second while visible. Pause freezes the displayed
snapshot and removes sampling; resuming starts a new interval. Hiding the tab
also stops sampling. Task and allocation traversal remain bounded. No register
probes, clock benchmarks, firmware changes or new interrupt-time memory queries
were introduced.

The interface review used the installed OS3 NDK exec/tasks.h, exec/memory.h and
Exec autodocs. [AddTask documentation](https://developer.amigaos3.net/autodocs/exec.library/AddTask.html)
describes the task memory list, and [AvailMem documentation](https://developer.amigaos3.net/autodocs/exec.library/AvailMem.html)
explains task-context requirements and snapshot limitations. The OS3 NDK
MEMF_TOTAL flag supplies total memory; OS4 memory semantics are not assumed.
