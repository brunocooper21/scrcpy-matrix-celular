"""Exercise the exact wizard functions with fake ADB; never opens a device or network."""
from pathlib import Path
import subprocess,tempfile,re,os
root=Path(__file__).resolve().parents[1]
src=(root/'app/src/flow_wifi_setup.inc').read_text()
def extract(name):
    m=re.search(r'(?m)^static (?:bool|unsigned|void|char \*)\n'+name+r'\(',src)
    assert m,name
    end=re.search(r'(?m)^}',src[m.end():]); assert end,name
    return src[m.start():m.end()+end.end()]
pre=r'''
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdbool.h>
#include <string.h>
#include "flow_wifi_profile.h"
#include "flow_device_identity.h"
#define SC_ADB_SILENT 7
#define SC_ADB_NO_STDOUT 1
enum {SC_ADB_DEVICE_SELECT_USB,SC_ADB_DEVICE_SELECT_SERIAL};
enum { MATRIX_STATUS_USB=1,MATRIX_STATUS_WIFI=2,MATRIX_STATUS_SAVED=4 };
struct sc_intr {int dummy;};
struct sc_adb_device {char *serial,*model;};
struct sc_adb_device_selector {int type;const char *serial;};
typedef struct {char serial[65];char ip[16];} MatrixWifiProfile;
static const char *reply, *reply2;
static unsigned n_reply;
static bool authorized,wrong_model,remote_mismatch,change_ip,connect_success,connected,saved,already,multiple_usb,usb_mismatch,no_wlan,no_usb;
static unsigned n_tcp,n_conn,n_usb,n_disc,n_ip;
static MatrixWifiProfile profile;
static void reset(void) {
 reply="S\n";reply2=NULL;n_reply=0; authorized=true; wrong_model=false; remote_mismatch=false;
 change_ip=false; connect_success=true; connected=false;saved=false;already=false;multiple_usb=false;usb_mismatch=false;no_wlan=false;no_usb=false;
 n_tcp=n_conn=n_usb=n_disc=n_ip=0;
}
static bool sc_j5_prepare_adb(bool a) {(void)a;return true;}
static bool sc_intr_init(struct sc_intr *i) {(void)i;return true;}
static void sc_intr_destroy(struct sc_intr *i) {(void)i;}
static bool sc_adb_start_server(struct sc_intr *i,unsigned f){(void)i;(void)f;return true;}
static bool sc_adb_count_usb(struct sc_intr *i,unsigned f,size_t *n){(void)i;(void)f;*n=no_usb?0:multiple_usb?2:1;return true;}
static bool sc_adb_select_device(struct sc_intr *i,const struct sc_adb_device_selector *s,unsigned f,struct sc_adb_device *d) {
 (void)i;(void)f;
 bool usb=s->type==SC_ADB_DEVICE_SELECT_USB;
 if(usb?(!authorized||multiple_usb||no_usb):!connected)return false;
 if(!usb)assert(!strcmp(s->serial,"192.168.50.23:5555"));
 d->serial=strdup(usb?"SYNTHETIC-A":s->serial);
 d->model=strdup(wrong_model?"SM-M526B":"SM-J530G");return true;
}
static void sc_adb_device_destroy(struct sc_adb_device *d){free(d->serial);free(d->model);}
static char *sc_adb_getprop(struct sc_intr *i,const char *target,const char *prop,unsigned f) {
 (void)i;(void)f;bool remote=strchr(target,':')!=NULL;
 if(remote?!connected:!authorized)return NULL;
 if(!strcmp(prop,"ro.serialno"))return strdup(((remote&&remote_mismatch)||(!remote&&usb_mismatch))?"SYNTHETIC-B":"SYNTHETIC-A");
 if(!strcmp(prop,"ro.product.model"))return strdup(wrong_model?"SM-M526B":"SM-J530G");
 if(!strcmp(prop,"service.adb.tcp.port"))return strdup(already?"5555":"-1");
 return NULL;
}
static char *sc_adb_get_device_ip(struct sc_intr *i,const char *serial,unsigned f) {
 (void)i;(void)serial;(void)f;++n_ip;
 if(no_wlan)return NULL;
 return strdup(change_ip&&n_ip>1?"192.168.50.24":"192.168.50.23");
}
static bool sc_adb_tcpip(struct sc_intr *i,const char *serial,unsigned port,unsigned f) {
 (void)i;(void)f;assert(!strcmp(serial,"SYNTHETIC-A")&&port==5555);++n_tcp;return true;
}
static bool sc_adb_connect(struct sc_intr *i,const char *endpoint,unsigned f) {
 (void)i;(void)f;assert(!strcmp(endpoint,"192.168.50.23:5555"));++n_conn;connected=connect_success;return connected;
}
static bool sc_adb_disconnect(struct sc_intr *i,const char *endpoint,unsigned f) {
 (void)i;(void)f;assert(!strcmp(endpoint,"192.168.50.23:5555"));++n_disc;connected=false;return true;
}
static bool sc_adb_usb(struct sc_intr *i,const char *serial,unsigned f) {
 (void)i;(void)f;assert(!strcmp(serial,"SYNTHETIC-A")||!strcmp(serial,"192.168.50.23:5555"));++n_usb;return true;
}
static bool sc_matrix_profile_save(const MatrixWifiProfile *p) {profile=*p;saved=true;return true;}
static bool sc_matrix_profile_load(MatrixWifiProfile *p){if(!saved)return false;*p=profile;return true;}
static void SDL_Delay(unsigned ms){(void)ms;}
static char *fake_fgets(char *buf,int n,FILE *file){(void)file;const char *chosen=(n_reply++==1&&reply2)?reply2:reply;if(!chosen)return NULL;snprintf(buf,n,"%s",chosen);return buf;}
#define fgets fake_fgets
'''
funcs=['sc_matrix_identity_ok','sc_matrix_connection_status','sc_matrix_print_connections','sc_matrix_connected_target','sc_matrix_connect_target','sc_matrix_configure_wifi_mode','sc_matrix_configure_wifi','sc_matrix_reconnect_wifi','sc_matrix_disable_wifi','sc_matrix_open_usb','sc_matrix_default_connection']
post=r'''
#undef fgets
int main(void) {
 unsigned checks=0;
 #define CK(x) do {assert(x);++checks;}while(0)
 CK(sc_matrix_private_ipv4("192.168.1.2"));
 CK(sc_matrix_private_ipv4("10.1.2.3"));
 CK(sc_matrix_private_ipv4("172.16.1.4"));
 CK(sc_matrix_private_ipv4("172.31.1.4"));
 CK(!sc_matrix_private_ipv4("172.32.1.4"));
 CK(!sc_matrix_private_ipv4("8.8.8.8"));
 CK(!sc_matrix_private_ipv4("127.0.0.1"));
 CK(!sc_matrix_private_ipv4("192.168.1.255"));
 CK(!sc_matrix_private_ipv4("192.168.1.0"));
 CK(!sc_matrix_private_ipv4("192.168.1.300"));
 CK(!sc_matrix_private_ipv4("192.168.01.2"));
 CK(!sc_matrix_private_ipv4("192.168.1.2:5555"));
 CK(!sc_matrix_private_ipv4("192.168.1.2&cmd"));
 CK(!sc_matrix_private_ipv4(""));
 CK(!sc_matrix_private_ipv4(NULL));
 CK(sc_matrix_serial_valid("SYNTHETIC-A"));
 CK(!sc_matrix_serial_valid("A & B"));
 CK(!sc_matrix_serial_valid(""));
 CK(!sc_matrix_serial_valid(NULL));
 CK(sc_matrix_setup_confirmed("S\n"));
 CK(sc_matrix_setup_confirmed("s\r\n"));
 CK(!sc_matrix_setup_confirmed("N\n"));
 CK(!sc_matrix_setup_confirmed("S extra\n"));
 CK(!sc_matrix_setup_confirmed(NULL));
 char *r;
 reset();reply="N\n";r=sc_matrix_configure_wifi();CK(!r&&!n_tcp&&!n_conn&&!saved&&!n_ip);
 reset();reply=NULL;r=sc_matrix_configure_wifi();CK(!r&&!n_tcp&&!n_conn&&!saved);
 reset();authorized=false;r=sc_matrix_configure_wifi();CK(!r&&!n_tcp&&!n_conn&&!saved);
 reset();wrong_model=true;r=sc_matrix_configure_wifi();CK(r&&n_tcp==1&&n_conn==1&&saved);free(r);
 reset();change_ip=true;r=sc_matrix_configure_wifi();CK(!r&&!n_tcp&&!n_conn&&!saved);
 reset();r=sc_matrix_configure_wifi();CK(r&&!strcmp(r,"192.168.50.23:5555")&&n_tcp==1&&n_conn==1&&saved);free(r);
 CK(!strcmp(profile.serial,"SYNTHETIC-A")&&!strcmp(profile.ip,"192.168.50.23"));
 connected=false;n_conn=0;r=sc_matrix_reconnect_wifi();CK(r&&n_conn==1);free(r);
 n_conn=0;r=sc_matrix_reconnect_wifi();CK(r&&n_conn==0);free(r);
 reply="N\n";CK(!sc_matrix_disable_wifi()&&n_usb==0);
 reply="S\n";CK(sc_matrix_disable_wifi()&&n_usb==1&&n_disc==1);
 reset();already=true;r=sc_matrix_configure_wifi();CK(r&&n_tcp==0&&n_conn==1);free(r);
 reset();remote_mismatch=true;r=sc_matrix_configure_wifi();CK(!r&&n_tcp==1&&n_conn==1&&n_usb==1&&n_disc==1&&!saved);
 reset();connect_success=false;r=sc_matrix_configure_wifi();CK(!r&&n_tcp==1&&n_conn==4&&n_usb==1&&!saved);
 reset();r=sc_matrix_reconnect_wifi();CK(!r&&!n_conn);
 reset();r=sc_matrix_configure_wifi();free(r);remote_mismatch=true;n_conn=0;
 r=sc_matrix_reconnect_wifi();CK(!r&&n_conn==0);
 reset();r=sc_matrix_open_usb();CK(r&&!strcmp(r,"SYNTHETIC-A")&&!n_tcp&&!n_conn&&!saved);free(r);
 reset();authorized=false;CK(!sc_matrix_open_usb()&&!n_tcp&&!n_conn);
 reset();multiple_usb=true;CK(!sc_matrix_open_usb()&&!n_tcp&&!n_conn);
 reset();wrong_model=true;r=sc_matrix_open_usb();CK(r&&!strcmp(r,"SYNTHETIC-A")&&!n_tcp&&!n_conn);free(r);
 reset();usb_mismatch=true;CK(!sc_matrix_open_usb()&&!n_tcp&&!n_conn);
 reset();saved=true;strcpy(profile.serial,"SYNTHETIC-B");r=sc_matrix_open_usb();CK(r&&!strcmp(r,"SYNTHETIC-A")&&!n_tcp&&!n_conn&&!strcmp(profile.serial,"SYNTHETIC-B"));free(r);
 reset();saved=true;strcpy(profile.serial,"SYNTHETIC-A");r=sc_matrix_open_usb();CK(r&&!strcmp(r,"SYNTHETIC-A")&&!n_tcp&&!n_conn);free(r);
 bool via_usb=false;
 reset();reply="N\n";r=sc_matrix_configure_wifi_mode(true,&via_usb);CK(r&&via_usb&&!strcmp(r,"SYNTHETIC-A")&&!n_tcp&&!n_conn&&!saved);free(r);
 reset();no_wlan=true;r=sc_matrix_configure_wifi_mode(true,&via_usb);CK(r&&via_usb&&!n_tcp&&!n_conn&&!saved);free(r);
 reset();reply="S\n";r=sc_matrix_configure_wifi_mode(true,&via_usb);CK(r&&!via_usb&&!strcmp(r,"192.168.50.23:5555")&&n_tcp==1&&n_conn==1&&saved);free(r);
 reset();wrong_model=true;reply="N\n";r=sc_matrix_configure_wifi_mode(true,&via_usb);CK(r&&via_usb&&!n_tcp&&!n_conn);free(r);
 reset();change_ip=true;r=sc_matrix_configure_wifi_mode(true,&via_usb);CK(!r&&!via_usb&&!n_tcp&&!n_conn);
 /* Direct-icon behavior: no fallback when USB is present but not authorized. */
 reset();wrong_model=true;reply="N\n";r=sc_matrix_default_connection(&via_usb);CK(r&&via_usb&&!strcmp(r,"SYNTHETIC-A")&&!n_tcp&&!n_conn);free(r);
 reset();saved=true;strcpy(profile.serial,"SYNTHETIC-B");reply="N\n";r=sc_matrix_default_connection(&via_usb);CK(r&&via_usb&&!n_conn&&!n_ip&&!strcmp(profile.serial,"SYNTHETIC-B"));free(r);
 reset();saved=true;strcpy(profile.serial,"SYNTHETIC-A");strcpy(profile.ip,"192.168.50.23");authorized=false;r=sc_matrix_default_connection(&via_usb);CK(!r&&!via_usb&&!n_conn&&!n_tcp);
 reset();multiple_usb=true;saved=true;strcpy(profile.serial,"SYNTHETIC-A");strcpy(profile.ip,"192.168.50.23");r=sc_matrix_default_connection(&via_usb);CK(!r&&!n_conn&&!n_tcp);
 reset();no_usb=true;saved=true;strcpy(profile.serial,"SYNTHETIC-A");strcpy(profile.ip,"192.168.50.23");r=sc_matrix_default_connection(&via_usb);CK(r&&!via_usb&&n_conn==1);free(r);
 reset();no_usb=true;r=sc_matrix_default_connection(&via_usb);CK(!r&&!n_conn);
 reset();wrong_model=true;usb_mismatch=true;r=sc_matrix_default_connection(&via_usb);CK(!r&&!n_conn&&!n_tcp);
 reset();reply="N\n";r=sc_matrix_configure_wifi_mode(true,&via_usb);CK(r&&via_usb&&!n_ip&&!n_tcp&&!n_conn&&!saved);free(r);
 reset();reply2="N\n";r=sc_matrix_configure_wifi_mode(true,&via_usb);CK(r&&via_usb&&n_ip==1&&!n_tcp&&!n_conn&&!saved);free(r);
 reset();saved=true;strcpy(profile.serial,"SYNTHETIC-A");strcpy(profile.ip,"192.168.50.23");reply=NULL;r=sc_matrix_default_connection(&via_usb);CK(r&&via_usb&&!n_ip&&!n_tcp&&!n_conn&&!n_reply);free(r);
 struct sc_intr fixture;
 reset();CK(sc_matrix_connection_status(&fixture,"SYNTHETIC-A",NULL)==MATRIX_STATUS_USB);
 strcpy(profile.serial,"SYNTHETIC-A");strcpy(profile.ip,"192.168.50.23");saved=true;connected=true;
 CK(sc_matrix_connection_status(&fixture,"SYNTHETIC-A",NULL)==(MATRIX_STATUS_USB|MATRIX_STATUS_WIFI|MATRIX_STATUS_SAVED));
 authorized=false;CK(sc_matrix_connection_status(&fixture,"SYNTHETIC-A",NULL)==(MATRIX_STATUS_WIFI|MATRIX_STATUS_SAVED));
 connected=false;CK(sc_matrix_connection_status(&fixture,"SYNTHETIC-A",NULL)==MATRIX_STATUS_SAVED);
 authorized=true;strcpy(profile.serial,"SYNTHETIC-B");CK(sc_matrix_connection_status(&fixture,"SYNTHETIC-A",NULL)==MATRIX_STATUS_USB);
 strcpy(profile.serial,"SYNTHETIC-A");connected=true;remote_mismatch=true;
 CK(sc_matrix_connection_status(&fixture,"SYNTHETIC-A",NULL)==(MATRIX_STATUS_USB|MATRIX_STATUS_SAVED));
 CK(sc_matrix_connection_status(&fixture,"",NULL)==0);
 CK(n_conn==0 && n_tcp==0 && n_usb==0);
 printf("%u verificacoes dos assistentes USB/Wi-Fi (ADB ficticio) aprovadas.\n",checks);
 return 0;
}
'''
with tempfile.TemporaryDirectory() as d:
    p=Path(d)/'test.c';p.write_text(pre+'\n'+'\n'.join(extract(f) for f in funcs)+'\n'+post)
    exe=Path(d)/'test'
    subprocess.run([os.environ.get('CC','cc'),'-D_GNU_SOURCE','-Wall','-Wextra','-Werror','-I',str(root/'app/src'),str(p),'-o',str(exe)],check=True)
    subprocess.run([str(exe)],check=True)
