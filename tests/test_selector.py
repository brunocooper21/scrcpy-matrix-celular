"""Compile only the pure selection functions from the real source, no ADB."""
from pathlib import Path
import subprocess, tempfile, re, os
root=Path(__file__).resolve().parents[1]
adb=root/'app/src/adb'
def read(name): return (adb/name).read_text()
def extract_function(text,name):
    m=re.search(r'(?m)^(?:static )?(?:bool|size_t|enum sc_adb_device_type)\n'+name+r'\s*\(',text)
    if not m: raise AssertionError(name)
    # All selected functions use the upstream convention: closing brace at column zero.
    end=re.search(r'(?m)^}',text[m.end():])
    if not end: raise AssertionError(name)
    return text[m.start():m.end()+end.end()]
def type_def(text,name):
    m=re.search(r'(?ms)^(?:enum|struct) '+name+r'\s*\{.*?^};',text)
    if not m: raise AssertionError(name)
    return m.group()
source='\n'.join([
    '#include <assert.h>\n#include <stdbool.h>\n#include <stddef.h>\n#include <string.h>\n#include <stdio.h>\n#include "flow_device_identity.h"',
    type_def(read('adb_device.h'),'sc_adb_device'),
    type_def(read('adb_device.h'),'sc_adb_device_type'),
    type_def(read('adb.h'),'sc_adb_device_selector_type'),
    type_def(read('adb.h'),'sc_adb_device_selector'),
    extract_function(read('adb_device.c'),'sc_adb_device_get_type'),
    extract_function(read('adb.c'),'sc_adb_accept_device'),
    extract_function(read('adb.c'),'sc_adb_devices_select'),
    extract_function(read('adb.c'),'sc_adb_test_j5_wifi'),
    r'''
int main(void) {
    assert(sc_adb_test_j5_wifi());
    struct sc_adb_device_selector sel={.type=SC_ADB_DEVICE_SELECT_J5_WIFI};
    struct sc_adb_device devices[]={
        {.serial="192.0.2.2:5555",.state="device",.model="SM_J530G"},
        {.serial="192.0.2.3:5555",.state="offline",.model="SM_J530G"},
        {.serial="192.0.2.4:5555",.state="device",.model="SM_M526B"}
    };
    size_t index;
    assert(sc_adb_devices_select(devices,3,&sel,&index)==1 && index==0);
    assert(sc_j5_identity_matches("SYNTHETIC-A","SYNTHETIC-A"));
    devices[0].state="offline";
    assert(sc_adb_devices_select(devices,3,&sel,&index)==0);
    devices[1].state="device";
    assert(sc_adb_devices_select(devices,3,&sel,&index)==1 && index==1);
    assert(!sc_j5_identity_matches("SYNTHETIC-A","SYNTHETIC-B"));
    devices[0].state="device";
    assert(sc_adb_devices_select(devices,3,&sel,&index)==2);
    printf("7 verificacoes de selecao ficticia, sem ADB.\n");
    return 0;
}
'''
])
with tempfile.TemporaryDirectory() as d:
    path=Path(d)/'test.c';path.write_text(source)
    out=Path(d)/'test'
    subprocess.run([os.environ.get("CC","cc"),"-Wall","-Wextra","-Werror","-I",str(root/'app/src'),str(path),"-o",str(out)],check=True)
    subprocess.run([str(out)],check=True)
