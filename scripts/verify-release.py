from pathlib import Path
import hashlib,json,re
root=Path(__file__).resolve().parents[1]
m=json.loads((root/'release-manifest.json').read_text())
for name,expected in m['files'].items():
    actual=hashlib.sha256((root/name).read_bytes()).hexdigest()
    assert actual==expected, f"Frozen source changed: {name}"
    print(f"verified {name} {actual}")
assert m['version']=='1.1.1'

# The distribution version is declared once more in meson.build; both must agree.
meson=(root/'meson.build').read_text()
declared=re.search(r"project\('busymate-ai-sdk-linux',\s*'c',\s*version:\s*'([^']+)'",meson)
assert declared and declared.group(1)==m['version'], 'meson.build version differs from release-manifest.json'
print(f"verified meson.build version {declared.group(1)}")

# Wire constants in the public header must match the manifest.
core=(root/'src/busymate/busymate-core.h').read_text()
assert f'#define BUSYMATE_BRIDGE_WIRE {m["identityWire"]["v2"]}' in core
assert f'#define BUSYMATE_BRIDGE_BUILD "{m["identityWire"]["v2Build"]}"' in core
assert f'#define BUSYMATE_MICROPHONE_WIRE {m["microphoneWire"]}' in core
assert f'#define BUSYMATE_MICROPHONE_ADAPTER "{m["microphoneAdapter"]}"' in core
assert f'channel={m["chatChannel"]}' in core
print('verified wire constants and chat channel')

# Every release attaches each adapterAssets file under its basename (listed in the checksum file).
adapters=m.get('adapterAssets') or []
assert adapters, 'release-manifest.json must declare adapterAssets'
names=[Path(a).name for a in adapters]
assert len(set(names))==len(names), 'adapterAssets basenames must be unique'
for a in adapters:
    assert a in m['files'], f'adapter asset not pinned in files: {a}'
    sha=hashlib.sha256((root/a).read_bytes()).hexdigest()
    assert sha==m['files'][a], f'adapter asset hash differs: {a}'
    print(f"verified adapter asset {Path(a).name} {sha}")

# Follow-ups and openers (1.1.0): the wire values the server and the chat page rely on.
fu=(root/'src/busymate/busymate-followups-types.h').read_text()
assert '#define BUSYMATE_FOLLOWUPS_HANDLER "busymate"' in fu
assert '#define BUSYMATE_FOLLOWUPS_PLATFORM "linux"' in fu
assert m['unreadWire']==1 and m['unreadVersion']=='1.0.0' and m['openersVersion']=='1.0.0'
core_fu=(root/'src/busymate-followups-core.c').read_text()
assert 'support.chat.v1.unread' in core_fu and 'support.chat.v1.identity' in core_fu and 'support.chat.v1.open' in core_fu
print('verified follow-ups and openers wire values')
