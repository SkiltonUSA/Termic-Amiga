#ifndef TERMIC_TELEMETRY_H
#define TERMIC_TELEMETRY_H
/* Samples describe interrupt observations, not elapsed wall time. */
static void sample_text(ULONG total,ULONG idle,ULONG rate,char *busy,char *rest,char *duration)
{
 if(!total || idle>total) {strcpy(busy,"N/A");strcpy(rest,"N/A");}
 else {snprintf(busy,16,"%lu%%",percent(total-idle,total));snprintf(rest,16,"%lu%%",percent(idle,total));}
 if(total && rate)snprintf(duration,40,"%lu.%02lu s",total/rate,(total%rate)*100/rate);
 else strcpy(duration,"N/A");
}
static const char metric_sources[]=
 "CPU: VBlank observations of Exec ThisTask; statistical, not exact CPU time.\n"
 "Sample span = observations / VBlank Hz; missed interrupts are not measured.\n"
 "Memory: AvailMem Chip/Fast snapshots; tracked task allocations are partial.\n"
 "Task: Exec state/priority; stack is capacity, not current stack usage.\n"
 "Signals: Exec received/wait masks (hex), not message counts or dependencies.\n"
 "Unavailable: CPU MHz/temperature, complete per-task heap/RSS, ARM load.\n"
 "Refresh target: 1 second while visible; Pause freezes the displayed snapshot.";
#endif
