/* Termic A314 Roadshow controls. Only fixed profile names reach AmigaDOS.
 * The worker runs these operations outside MUI. AGPL-3.0-or-later. */
#ifndef TERMIC_A314_NETWORK_H
#define TERMIC_A314_NETWORK_H
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *a314_names[] = {"TermicA314", "A314Eth", "A314Nic", "A314", NULL};
enum A314Action { A314_CHECK, A314_START, A314_STOP };
enum A314State { A314_ERROR, A314_OFF, A314_ON, A314_BUSY, A314_NO_IP, A314_OTHER };
struct A314Result {
    enum A314State state;
    char address[16];
    const char *note;
};
/* Return a bounded heap copy of command output, NULL on error. */
static char *a314_capture(const char *command);
static char *a314_profile(const char *name, char *path);
static int a314_prepare(int portable);

static int a314_equal(const char *s, const char *other)
{
    while (*s && tolower((unsigned char)*s)==tolower((unsigned char)*other)) { s++; other++; }
    return !*s && !*other;
}
static int a314_driver(const char *s)
{
    const char *base=s;
    while (*s) { if (*s==':' || *s=='/') base=s+1; s++; }
    return a314_equal(base,"a314eth.device");
}
/* Check the config before Add and the actual live binding before Remove. */
struct A314Profile {
    char address[16], mask[16];
};
static int a314_ipv4(const char *s);
static int a314_config(char *text, struct A314Profile *profile)
{
    char *line, key[64], value[256];
    int found=0;
    profile->address[0]=profile->mask[0]=0;
    for (line=strtok(text,"\r\n"); line; line=strtok(NULL,"\r\n")) {
        if (sscanf(line," %63[^= \t] = %255s",key,value)!=2) continue;
        if (a314_equal(key,"address") || a314_equal(key,"netmask")) {
            char *field=a314_equal(key,"address")?profile->address:profile->mask;
            if (*field || strlen(value)>15 || !a314_ipv4(value)) return 0;
            strcpy(field,value);
            continue;
        }
        if (!a314_equal(key,"device")) continue;
        if (found || !a314_driver(value)) return 0;
        found=a314_equal(value,"TF4060:a314/Devs/a314eth.device") ? 2 : 1;
    }
    return found;
}
static int a314_bound(char *text)
{
    char *line, path[256];
    for (line=strtok(text,"\r\n"); line; line=strtok(NULL,"\r\n"))
        if (sscanf(line," Device name = %255s",path)==1) return a314_driver(path);
    return 0;
}
static int a314_ipv4(const char *s)
{
    int i;
    if (!strcmp(s,"0.0.0.0")) return 0;
    for (i=0;i<4;i++) {
        unsigned n=0;
        if (!isdigit((unsigned char)*s)) return 0;
        while (isdigit((unsigned char)*s)) {
            n=n*10+(*s++-'0');
            if (n>255) return 0;
        }
        if (i<3 && *s++!='.') return 0;
    }
    return !*s;
}
/* Compare numeric addresses, including non-octet masks. Only validated
 * dotted quads reach this conversion. A missing mask permits exact checks. */
static unsigned long a314_number(const char *s)
{
    unsigned long n=0;
    for (;;) {
        n=(n<<8) | strtoul(s,NULL,10);
        s=strchr(s,'.');
        if (!s) break;
        s++;
    }
    return n;
}
static int a314_overlap(char *table,const struct A314Profile *profile)
{
    char *line,ip[32],name[64];
    unsigned long network,mask;
    unsigned i;
    if (!table) return -1;
    if (!strncmp(table,"No interfaces are currently available.",38)) return 0;
    if (!strstr(table,"Address") || !strstr(table,"Status")) return -1;
    mask=*profile->mask?a314_number(profile->mask):0xffffffffUL;
    network=*profile->address?a314_number(profile->address)&mask:0;
    for (line=strtok(table,"\r\n");line;line=strtok(NULL,"\r\n")) {
        if (sscanf(line,"%63s %*s %*s %31s",name,ip)!=2) return -1;
        if (a314_equal(name,"Name")) continue;
        for (i=0;a314_names[i];i++)
            if (a314_equal(name,a314_names[i])) return -1;
        if (!strcmp(ip,"-") || !strcmp(ip,"0.0.0.0")) continue;
        if (!a314_ipv4(ip)) return -1;
        if (*profile->address && (a314_number(ip)&mask)==network) return 1;
    }
    return 0;
}
/* Reject unfamiliar output instead of assuming that no interface is up. */
static enum A314State a314_rows(char *text,const char *name,char *address)
{
    char *line, key[64], ip[32], status[16];
    unsigned i;
    int other=0;
    if (!strncmp(text,"No interfaces are currently available.",38)) return A314_OFF;
    if (!strstr(text,"Address") || !strstr(text,"Status")) return A314_ERROR;
    for (line=strtok(text,"\r\n"); line; line=strtok(NULL,"\r\n")) {
        if (sscanf(line,"%63s",key)!=1) continue;
        if (!a314_equal(key,name)) {
            for (i=0;a314_names[i];i++)
                if (a314_equal(key,a314_names[i])) other=1;
            continue;
        }
        if (sscanf(line,"%*s %*s %*s %31s %*s %*s %*s %*s %*s %15s",ip,status)!=2)
            return A314_ERROR;
        if (!strcmp(ip,"-") || !strcmp(ip,"0.0.0.0")) return A314_NO_IP;
        if (!a314_equal(status,"Up") || !a314_ipv4(ip) || strlen(ip)>15) return A314_ERROR;
        strcpy(address,ip);
        return A314_ON;
    }
    return other ? A314_OTHER : A314_OFF;
}
static int a314_sockets(char *text,const char *address)
{
    size_t len=strlen(address);
    char *line,local[80],remote[80];
    if (!strncmp(text,"No TCP sockets are currently in use.",36)) return 0;
    if (!strstr(text,"Local") || !strstr(text,"Remote") || !strstr(text,"Status")) return -1;
    for (line=strtok(text,"\r\n");line;line=strtok(NULL,"\r\n")) {
        if (sscanf(line,"%79s %79s",local,remote)!=2) return -1;
        if (!strncmp(local,address,len) && local[len]==':' && strcmp(remote,"-")) return 1;
    }
    return 0;
}
static int a314_running(char *text)
{
    char *p;
    for (p=text;*p;p++) *p=tolower((unsigned char)*p);
    return strstr(text,"addnetinterface") || strstr(text,"removenetinterface") ||
           strstr(text,"configurenetinterface");
}
static struct A314Result a314_network(enum A314Action action, unsigned index)
{
    struct A314Result r={A314_ERROR,"","Cannot read Roadshow status."};
    const char *name;
    char cmd[160],path[96],*data;
    struct A314Profile profile;
    int driver, busy, changed=0;
    if (index>=sizeof(a314_names)/sizeof(a314_names[0])-1) return r;
    name=a314_names[index];
    if (action!=A314_CHECK) {
        data=a314_capture("C:Status");
        busy=!data || a314_running(data);
        free(data);
        if (busy) { r.note="Check Shell Status for another network operation."; return r; }
    }
    for (;;) {
        r.address[0]=0;
        data=a314_capture("C:ShowNetStatus INTERFACES");
        r.state=data?a314_rows(data,name,r.address):A314_ERROR;
        free(data);
        if (r.state==A314_ERROR) return r;
        if (r.state==A314_OTHER) {
            r.note=action==A314_STOP?"Selected link is absent. Another profile is loaded.":
                                      "Another A314 profile is loaded. Select that profile.";
            return r;
        }
        if (r.state==A314_OFF) {
            if (changed || action==A314_STOP) {
                r.note=action==A314_STOP?"Stopped.":"Start failed. Check the Pi and driver.";
                return r;
            }
            data=a314_profile(name,path);
            if (!data) {
                r.state=A314_ERROR;
                r.note="No profile. Check Program/Config or DEVS:NetInterfaces.";
                return r;
            }
            driver=a314_config(data,&profile);
            free(data);
            if (!driver) { r.state=A314_ERROR; r.note="Check a314eth.device and the profile addresses."; return r; }
            data=a314_capture("C:ShowNetStatus INTERFACES");
            busy=a314_overlap(data,&profile);
            free(data);
            if (busy) {
                r.state=A314_ERROR;
                r.note=busy>0?"A314 network overlaps another interface. Check addresses.":
                              "Cannot verify other interfaces. Refresh before starting.";
                return r;
            }
            if (action==A314_CHECK) { r.note="Offline. Profile found."; return r; }
            if (!a314_prepare(driver==2)) {
                r.note="Load the matching A314 driver first. See Help.";
                return r;
            }
            snprintf(cmd,sizeof(cmd),"C:AddNetInterface %s TIMEOUT 10",path);
        } else {
            snprintf(cmd,sizeof(cmd),"C:ShowNetStatus %s",name);
            data=a314_capture(cmd);
            driver=data && a314_bound(data);
            free(data);
            if (!driver) {
                r.state=A314_ERROR;
                r.note="Cannot confirm the live A314 driver.";
                return r;
            }
            if (r.state==A314_NO_IP) {
                r.note="No usable address. Check the link and profile.";
            } else {
                data=a314_capture("C:ShowNetStatus TCPSOCKETS ALL");
                busy=data?a314_sockets(data,r.address):-1;
                free(data);
                if (busy) {
                    r.state=A314_BUSY;
                    r.note=busy>0?"In use. Disconnect TCP clients before stopping.":"Cannot verify TCP clients. Stop blocked.";
                    return r;
                }
                r.note=changed && action==A314_STOP?"Still online. Roadshow did not remove the link.":"Online.";
            }
            if (action!=A314_STOP || changed) return r;
            snprintf(cmd,sizeof(cmd),"C:RemoveNetInterface INTERFACE %s",name);
        }
        /* A DHCP timeout can return success. Always query the actual state. */
        free(a314_capture(cmd));
        changed=1;
    }
}
#endif
