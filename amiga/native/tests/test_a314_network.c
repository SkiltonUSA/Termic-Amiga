/* Roadshow transcript replay. No sockets, real commands or drivers. */
#include <assert.h>
#include "../a314_network.h"

static const char *header="Name MTU Type Address Received Sent Dropped Overruns Unknown Status\n";
static const char *lan="x-surf-100 1500 Ethernet 10.0.0.40 34 12 0 0 5 Up\n";
static const char *profile="# driver\ndevice=TF4060:a314/Devs/a314eth.device\nunit=0\naddress=192.168.2.2\n";
static const char *live="Device name                  = TF4060:a314/Devs/a314eth.device\n";
static const char *sockets="No TCP sockets are currently in use.\n";
static const char *processes="Process 1: Loaded as command: Workbench\n";
static int added,removed,online,noip,refuse,driver_ok=1;
static char *copy_text(const char *s)
{
    char *p;
    if (!s) return NULL;
    p=malloc(strlen(s)+1);
    assert(p);
    return strcpy(p,s);
}
static char *a314_profile(const char *name,char *path)
{
    snprintf(path,96,"DEVS:NetInterfaces/%s",name);
    return copy_text(profile);
}
static int a314_prepare(int portable) { assert(portable); return driver_ok; }
static char *a314_capture(const char *cmd)
{
    char lines[512];
    if (!strcmp(cmd,"C:Status")) return copy_text(processes);
    if (!strcmp(cmd,"C:ShowNetStatus INTERFACES")) {
        snprintf(lines,sizeof(lines),"%s%s",header,lan);
        if (online) strcat(lines,noip?"TermicA314 1500 Ethernet - 0 0 0 0 0 Up\n":
                           "TermicA314 1500 Ethernet 192.168.2.2 85 69 0 0 25 Up\n");
        return copy_text(lines);
    }
    if (!strcmp(cmd,"C:ShowNetStatus TermicA314")) return copy_text(live);
    if (!strcmp(cmd,"C:ShowNetStatus TCPSOCKETS ALL")) return copy_text(sockets);
    if (!strcmp(cmd,"C:AddNetInterface DEVS:NetInterfaces/TermicA314 TIMEOUT 10")) {
        added++; online=1; return copy_text("Interface added");
    }
    assert(!strcmp(cmd,"C:RemoveNetInterface INTERFACE TermicA314"));
    removed++;
    if (!refuse) online=0;
    return NULL;
}
int main(void)
{
    char alias[]=" Device = DEVS:a314eth.device\r\n",duplicate[]="device=a314eth.device\ndevice=x-surf-100.device";
    char addr[16],empty[]="No interfaces are currently available.\n",bad[]="Cannot open bsdsocket.library";
    struct A314Result r;
    struct A314Profile cfg;
    const char *normal=profile;
    assert(a314_config(alias,&cfg)==1 && !a314_config(duplicate,&cfg));
    assert(a314_rows(empty,"TermicA314",addr)==A314_OFF && a314_rows(bad,"TermicA314",addr)==A314_ERROR);
    assert(!a314_ipv4("0.0.0.0") && !a314_ipv4("256.0.0.1") && !a314_ipv4("192.168"));
    assert(a314_network(A314_CHECK,0).state==A314_OFF);
    profile="device=TF4060:a314/Devs/a314eth.device\naddress=10.0.0.40\n";
    assert(a314_network(A314_START,0).state==A314_ERROR && !added);
    profile="device=TF4060:a314/Devs/a314eth.device\naddress=10.0.0.51\nnetmask=255.255.255.224\n";
    assert(a314_network(A314_CHECK,0).state==A314_ERROR);
    assert(a314_network(A314_START,0).state==A314_ERROR && !added);
    profile="device=TF4060:a314/Devs/a314eth.device\naddress=10.0.0.65\nnetmask=255.255.255.224\n";
    assert(a314_network(A314_CHECK,0).state==A314_OFF);
    profile=normal;
    driver_ok=0;
    assert(a314_network(A314_START,0).state==A314_OFF && !added);
    driver_ok=1;
    processes="Process 10: Loaded as command: C:AddNetInterface";
    assert(a314_network(A314_START,0).state==A314_ERROR && !added);
    processes="Process 1: Workbench";
    r=a314_network(A314_START,0);
    assert(r.state==A314_ON && !strcmp(r.address,"192.168.2.2") && added==1);
    assert(a314_network(A314_START,0).state==A314_ON && added==1);
    assert(a314_network(A314_START,1).state==A314_OTHER && added==1);
    sockets="Local Remote Rcv.len Snd.len Status\n192.168.2.2:2345 192.168.2.1:57730 0 0 Established\n";
    assert(a314_network(A314_STOP,0).state==A314_BUSY && !removed);
    sockets=NULL;
    assert(a314_network(A314_STOP,0).state==A314_BUSY && !removed);
    sockets="Local Remote Status\n0.0.0.0:2345 - 0 0 Listening for connection\n192.168.2.20:123 10.0.0.1:34 0 0 Established\n";
    refuse=1;
    assert(a314_network(A314_STOP,0).state==A314_ON && removed==1);
    refuse=0;
    assert(a314_network(A314_STOP,0).state==A314_OFF && removed==2);
    assert(a314_network(A314_STOP,0).state==A314_OFF && removed==2);
    noip=1;
    assert(a314_network(A314_START,0).state==A314_NO_IP && added==2);
    live="Device name = x-surf-100.device\n";
    assert(a314_network(A314_STOP,0).state==A314_ERROR && removed==2);
    online=0;profile="device=x-surf-100.device\n";
    assert(a314_network(A314_START,0).state==A314_ERROR && added==2);
    profile=NULL;
    assert(a314_network(A314_START,1).state==A314_ERROR && added==2);
    puts("PASS A314 Roadshow start, stop, busy, conflicting driver and timeout");
    return 0;
}
