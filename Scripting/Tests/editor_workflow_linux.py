"""Exercise the real SDL3/Vulkan BitForge Editor on an isolated X11 display."""

import argparse
import ctypes as c
import ctypes.util
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
import time

parser = argparse.ArgumentParser()
parser.add_argument("editor", type=Path)
parser.add_argument("repo", type=Path)
parser.add_argument("cache", type=Path)
parser.add_argument("mode", choices=("dev", "debug", "hybrid", "browser", "members", "modes", "search", "cache", "conditions", "watches", "diff", "merge", "merge-wires", "merge-dangling", "rename", "batch-defaults", "unsigned", "double", "wide-integer", "layout-persistence", "main-shell", "main-shell-graph-embedded", "main-shell-compact", "main-shell-browser-restore", "main-shell-panel-restore", "main-shell-layout-reset", "main-shell-layout-recovery", "main-shell-layout-migration", "main-shell-docking", "main-shell-center-docking", "main-shell-output-log", "main-shell-scene-overflow", "parameter-default", "function-authoring", "try-call-authoring", "native-authoring", "widening", "recover-conversion", "bit-shift", "boolean", "remainder", "negate", "string", "string-ops", "string-field", "enum-values", "enum-field", "struct-values", "struct-field", "struct-reload", "nested-values", "nested-field", "struct-pins", "macro-authoring", "macro-specialization"))
args = parser.parse_args()
long_input_events = args.mode in ("batch-defaults", "diff", "unsigned", "double", "wide-integer", "layout-persistence", "main-shell", "main-shell-graph-embedded", "main-shell-compact", "main-shell-browser-restore", "main-shell-panel-restore", "main-shell-layout-reset", "main-shell-layout-recovery", "main-shell-layout-migration", "main-shell-docking", "main-shell-center-docking", "main-shell-output-log", "main-shell-scene-overflow", "parameter-default", "function-authoring", "try-call-authoring", "native-authoring", "widening", "recover-conversion", "bit-shift", "boolean", "remainder", "negate", "string", "string-ops", "string-field", "enum-values", "enum-field", "struct-values", "struct-field", "struct-reload", "nested-values", "nested-field", "struct-pins", "macro-authoring", "macro-specialization")
args.editor = args.editor.resolve()
args.repo = args.repo.resolve()
args.cache = args.cache.resolve()

def decode_main_dock_config(config_text):
    match = re.search(r"(?m)^main_dock\s*=\s*(\S+)$", config_text)
    if not match:
        return ""
    value = match.group(1)
    prefix = "BFDOCKHEX1:"
    if not value.startswith(prefix):
        return value
    try:
        return bytes.fromhex(value[len(prefix):]).decode("utf-8")
    except (ValueError, UnicodeDecodeError):
        return ""

def has_center_docked_viewport_and_components(dock_data):
    return re.search(
        r"T 2\n(?:16:scene\.components|14:scene\.viewport)\n14:scene\.viewport\n16:scene\.components\n",
        dock_data) is not None

if not args.editor.is_file() or not args.cache.is_dir():
    parser.error("expected a built editor and its warm shader cache")
if not shutil.which("import"):
    parser.error("ImageMagick import is required for screenshots")
if args.mode == "main-shell-output-log" and not shutil.which("xclip"):
    parser.error("xclip is required to verify the Output Log clipboard action")
x = c.CDLL(ctypes.util.find_library("X11"))
xt = c.CDLL(ctypes.util.find_library("Xtst"))
D, W, U, I = c.c_void_p, c.c_ulong, c.c_uint, c.c_int

def bind(lib, name, ret, types):
    fn = getattr(lib, name)
    fn.restype, fn.argtypes = ret, types
    return fn

open_display = bind(x, "XOpenDisplay", D, [c.c_char_p])
root_window = bind(x, "XDefaultRootWindow", W, [D])
query_tree = bind(x, "XQueryTree", I,[D,W,c.POINTER(W),c.POINTER(W),c.POINTER(c.POINTER(W)),c.POINTER(U)])
fetch_name = bind(x, "XFetchName", I, [D,W,c.POINTER(c.c_char_p)])
translate = bind(x,"XTranslateCoordinates",I,[D,W,W,I,I,c.POINTER(I),c.POINTER(I),c.POINTER(W)])
flush = bind(x,"XFlush",I,[D])
free = bind(x,"XFree",I,[D])
focus = bind(x,"XSetInputFocus",I,[D,W,I,W])
raise_window = bind(x,"XRaiseWindow",I,[D,W])
key_code = bind(x,"XKeysymToKeycode",c.c_ubyte,[D,W])
key_symbol = bind(x,"XStringToKeysym",W,[c.c_char_p])
motion = bind(xt,"XTestFakeMotionEvent",I,[D,I,I,I,W])
button = bind(xt,"XTestFakeButtonEvent",I,[D,U,I,W])
key = bind(xt,"XTestFakeKeyEvent",I,[D,U,I,W])
get_geometry = bind(x,"XGetGeometry",U,[D,W,c.POINTER(W),c.POINTER(I),c.POINTER(I),
                                         c.POINTER(U),c.POINTER(U),c.POINTER(U),c.POINTER(U)])

class XWindowAttributes(c.Structure):
    _fields_=[("x",I),("y",I),("width",I),("height",I),("border_width",I),("depth",I),
              ("visual",D),("root",W),("c_class",I),("bit_gravity",I),("win_gravity",I),
              ("backing_store",I),("backing_planes",c.c_ulong),("backing_pixel",c.c_ulong),
              ("save_under",I),("colormap",W),("map_installed",I),("map_state",I),
              ("all_event_masks",c.c_long),("your_event_mask",c.c_long),
              ("do_not_propagate_mask",c.c_long),("override_redirect",I),("screen",D)]

get_window_attributes = bind(x,"XGetWindowAttributes",I,[D,W,c.POINTER(XWindowAttributes)])

class ClientData(c.Union):
    _fields_=[("b",c.c_char*20),("s",c.c_short*10),("l",c.c_long*5)]

class ClientMessage(c.Structure):
    _fields_=[("type",I),("serial",c.c_ulong),("send_event",I),("display",D),
              ("window",W),("message_type",W),("format",I),("data",ClientData)]

class XEvent(c.Union):
    _fields_=[("type",I),("xclient",ClientMessage),("pad",c.c_long*24)]

send_event = bind(x,"XSendEvent",I,[D,W,I,c.c_long,c.POINTER(XEvent)])
intern_atom = bind(x,"XInternAtom",W,[D,c.c_char_p,I])
display = open_display(None)
assert display, "isolated X11 display unavailable"
root = root_window(display)

def find_window():
    r,p,n,children = W(),W(),U(),c.POINTER(W)()
    assert query_tree(display,root,c.byref(r),c.byref(p),c.byref(children),c.byref(n))
    try:
        for w in list(children[:n.value]):
            title = c.c_char_p()
            if fetch_name(display,w,c.byref(title)) and title.value:
                try:
                    if b"BitForge Editor" in title.value:
                        return w
                finally:
                    free(title)
    finally:
        if children:
            free(children)

def wait_for(check, seconds=60):
    until=time.monotonic()+seconds
    while time.monotonic()<until:
        value=check()
        if value:
            return value
        time.sleep(.1)
    raise RuntimeError("timed out waiting for " + str(check))

def click(px,py):
    motion(display,-1,offset_x.value+round(px*scale_x),offset_y.value+round(py*scale_y),0)
    button(display, 1, 1, 0)
    flush(display)
    time.sleep(.18 if long_input_events else .085)
    button(display, 1, 0, 0)
    flush(display)
    time.sleep(.20 if long_input_events else .12)

def move_pointer(px,py):
    motion(display,-1,offset_x.value+round(px*scale_x),offset_y.value+round(py*scale_y),0)
    flush(display)
    time.sleep(.25)

def drag(a,b):
    motion(display,-1,offset_x.value+round(a[0]*scale_x),offset_y.value+round(a[1]*scale_y),0)
    button(display, 1, 1, 0)
    flush(display)
    time.sleep(.13)
    motion(display, -1, offset_x.value + round(b[0]*scale_x), offset_y.value + round(b[1]*scale_y), 0)
    flush(display)
    time.sleep(.13)
    button(display, 1, 0, 0)
    flush(display)
    time.sleep(.18)

def drag_cancel(a,b):
    motion(display, -1, offset_x.value + round(a[0]*scale_x), offset_y.value + round(a[1]*scale_y), 0)
    button(display, 1, 1, 0)
    flush(display)
    time.sleep(.13)
    motion(display, -1, offset_x.value + round(b[0]*scale_x), offset_y.value + round(b[1]*scale_y), 0)
    flush(display)
    time.sleep(.13)
    escape = key_code(display, key_symbol(b"Escape"))
    key(display, escape, 1, 0)
    flush(display)
    time.sleep(.13)
    key(display, escape, 0, 0)
    button(display, 1, 0, 0)
    flush(display)
    time.sleep(.18)

def pan(a,b):
    motion(display, -1, offset_x.value + round(a[0]*scale_x), offset_y.value + round(a[1]*scale_y), 0)
    button(display, 2, 1, 0)
    flush(display)
    time.sleep(.15)
    motion(display, -1, offset_x.value + round(b[0]*scale_x), offset_y.value + round(b[1]*scale_y), 0)
    flush(display)
    time.sleep(.2)
    button(display, 2, 0, 0)
    flush(display)
    time.sleep(.25)

def wheel(px,py,steps):
    motion(display,-1,offset_x.value+round(px*scale_x),offset_y.value+round(py*scale_y),0)
    flush(display)
    event_button=4 if steps>0 else 5
    for _ in range(abs(steps)):
        button(display,event_button,1,0)
        flush(display)
        button(display,event_button,0,0)
        flush(display)
        time.sleep(.08)
    time.sleep(.2)

def close_window(window):
    event=XEvent()
    event.xclient.type=33 # ClientMessage
    event.xclient.serial=0
    event.xclient.send_event=1
    event.xclient.display=display
    event.xclient.window=window
    event.xclient.message_type=intern_atom(display,b"WM_PROTOCOLS",0)
    event.xclient.format=32
    event.xclient.data.l[0]=intern_atom(display,b"WM_DELETE_WINDOW",0)
    event.xclient.data.l[1]=0 # CurrentTime
    assert send_event(display,window,0,0,c.byref(event)), "send graceful SDL window close"
    flush(display)

def keyboard(letter, control=False, shift=False, alt=False):
    def code(name):
        return key_code(display, key_symbol(name.encode("ascii")))
    if control:
        key(display,code("Control_L"),1,0)
    if alt:
        key(display,code("Alt_L"),1,0)
    if shift:
        key(display,code("Shift_L"),1,0)
    key(display, code(letter), 1, 0)
    flush(display)
    time.sleep(.18 if long_input_events else .08)
    key(display,code(letter),0,0)
    if shift:
        key(display,code("Shift_L"),0,0)
    if control:
        key(display,code("Control_L"),0,0)
    if alt:
        key(display,code("Alt_L"),0,0)
    flush(display)
    time.sleep(.20 if long_input_events else .12)

def type_text(text):
    for character in text:
        if character == ":":
            keyboard("semicolon",shift=True)
        elif character == "=":
            keyboard("equal")
        elif character == "_":
            keyboard("minus",shift=True)
        elif character == "$":
            keyboard("4",shift=True)
        elif character == ".":
            keyboard("period")
        elif character == " ":
            keyboard("space")
        elif character.isupper():
            keyboard(character.lower(),shift=True)
        else:
            keyboard(character)

work=Path(tempfile.mkdtemp(prefix="bitforge-workspace-ui."))
print(work,flush=True)
(work/"Content").symlink_to(args.repo/"Content",target_is_directory=True)
(work/"fonts").symlink_to(args.editor.parent/"fonts",target_is_directory=True)
(work/"shaders").symlink_to(args.cache, target_is_directory=True)
print("shared shader cache:", args.cache, flush=True)
full_resolution_modes = ("main-shell", "main-shell-graph-embedded", "main-shell-panel-restore", "main-shell-layout-reset", "main-shell-layout-recovery", "main-shell-layout-migration", "main-shell-docking", "main-shell-center-docking", "main-shell-output-log", "main-shell-scene-overflow")
window_base_width = 960 if args.mode in ("main-shell-compact", "main-shell-browser-restore") else 1600 if args.mode in full_resolution_modes else 1280
window_base_height = 900 if args.mode in full_resolution_modes else 760
config_text = f"width = {window_base_width}\nheight = {window_base_height}\nwindow_maximized = false\n"
if args.mode in ("main-shell", "main-shell-graph-embedded"):
    recent_scene = args.repo / "Content" / "models" / "suzanne.wiscene"
    config_text += f"\n[recent]\n0 = {recent_scene}\n"
if args.mode == "main-shell-browser-restore":
    browser_height = float(os.environ.get("BITFORGE_SMOKE_BROWSER_HEIGHT", "294"))
    config_text += f"\n[layout]\ncontent_browser.height = {browser_height}\n"
if args.mode == "main-shell-panel-restore":
    config_text += "\n[layout]\ncomponents.visible = false\noutliner.visible = false\ndetails.visible = true\ncontent_browser.visible = true\ncontent_browser.height = 360\n"
if args.mode == "main-shell-layout-reset":
    config_text += "\n[layout]\ncomponents.visible = false\ncomponents.width = 460\nentities.height = 180\ncontent_browser.visible = true\ncontent_browser.height = 360\n"
if args.mode == "main-shell-layout-recovery":
    config_text += "\n[layout]\ncomponents.visible = true\ncontent_browser.visible = true\ncontent_browser.height = 360\nmain_dock = BFDOCKHEX1:broken\n"
if args.mode == "main-shell-layout-migration":
    legacy_dock = ("BFDOCK 1\nH 0.788485587\nV 0.64\n"
                   "T 1\n14:scene.viewport\n14:scene.viewport\n"
                   "T 2\n15:content.browser\n15:content.browser\n10:output.log\n"
                   "T 1\n16:scene.components\n16:scene.components\n")
    config_text += ("\n[layout]\ncomponents.visible = true\ncontent_browser.visible = true\n"
                    "output_log.visible = false\nmain_dock_content_open = true\nmain_dock_output_open = true\n"
                    "main_dock_customized = false\nmain_dock = BFDOCKHEX1:" + legacy_dock.encode().hex() + "\n")
if args.mode == "main-shell-docking":
    config_text += "\n[layout]\ncomponents.visible = true\ncontent_browser.visible = true\ncontent_browser.height = 280\n"
if args.mode == "main-shell-center-docking":
    config_text += "\n[layout]\ncomponents.visible = true\ncontent_browser.visible = true\ncontent_browser.height = 280\n"
(work/"config.ini").write_text(config_text)
samples = args.repo / "Samples" / "BitForgeScripting"
graph = work / "Graph.bf"
layout = work / "Graph.bflayout"
entry = graph
if args.mode in ("dev", "cache", "diff", "merge", "merge-wires", "merge-dangling", "batch-defaults"):
    fixture = samples / "Source" / "Answer.bf"
    shutil.copy2(fixture.with_suffix(".bflayout"), layout)
    if args.mode == "merge":
        shutil.copy2(fixture, work / "base.bf")
        incoming_text = fixture.read_text().replace('"42"', '"9"').replace('"Answer"', '"Incoming graph"')
        (work / "incoming.bf").write_text(incoming_text)
        base_layout = layout.read_text()
        ours_layout = base_layout.replace("102 10240", "102 20480")
        incoming_layout = base_layout.replace("102 10240", "102 30720").replace("245760 20480", "245760 40960")
        (work / "base.bflayout").write_text(base_layout)
        (work / "incoming.bflayout").write_text(incoming_layout)
        layout.write_text(ours_layout)
    elif args.mode in ("merge-wires", "merge-dangling"):
        base_wiring = fixture.read_text().replace("  edge 103 105", """  node 110 "return"
    pin 111 exec-in "in" "" ""
    endpin
  endnode
  node 112 "return"
    pin 113 exec-in "in" "" ""
    endpin
  endnode
  edge 103 105""")
        ours_wiring = base_wiring.replace("edge 103 105", "edge 103 111")
        incoming_wiring = base_wiring.replace("edge 103 105", "edge 103 113")
        if args.mode == "merge-dangling":
            ours_wiring = base_wiring.replace(
                '  node 110 "return"\n    pin 111 exec-in "in" "" ""\n    endpin\n  endnode\n', '')
            incoming_wiring = base_wiring.replace("edge 103 105", "edge 103 111")
        (work / "base.bf").write_text(base_wiring)
        (work / "incoming.bf").write_text(incoming_wiring)
elif args.mode == "rename":
    fixture = samples / "Source" / "FloatingPoint.bf"
elif args.mode == "unsigned":
    fixture = samples / "Unsigned" / "Counter.bf"
elif args.mode == "double":
    fixture = samples / "Double" / "Counter.bf"
elif args.mode == "wide-integer":
    fixture = samples / "WideInteger" / "Counter.bf"
elif args.mode == "enum-field":
    fixture = samples / "Actor" / "EnumFields.bf"
    shutil.copy2(samples / "ControlFlow" / "Enums.bf", work / "Enums.bf")
    entry = work / "EnumFields.bfproj"
    entry.write_text('bitforge-project 1\nname "Enum field smoke"\nsource-root "."\n')
elif args.mode in ("struct-field", "struct-reload", "nested-field"):
    fixture = samples / "Actor" / ("NestedStructFields.bf" if args.mode == "nested-field" else "StructFields.bf")
    shutil.copy2(samples / "ControlFlow" / "Enums.bf", work / "Enums.bf")
    structs_path = work / "Structs.bf"
    shutil.copy2(samples / "ControlFlow" / "Structs.bf", structs_path)
    if args.mode == "struct-reload":
        structs_path.write_text(structs_path.read_text().split("\ngraph ", 1)[0] + "\n")
    entry = work / "StructFields.bfproj"
    entry.write_text('bitforge-project 1\nname "Struct field smoke"\nsource-root "."\n')
elif args.mode in ("nested-values", "struct-pins"):
    fixture = samples / "ControlFlow" / "Structs.bf"
    shutil.copy2(samples / "ControlFlow" / "Enums.bf", work / "Enums.bf")
    entry = work / "NestedValues.bfproj"
    entry.write_text('bitforge-project 1\nname "Nested struct smoke"\nsource-root "."\n')
    if args.mode == "struct-pins":
        layout.write_text("""bitforge-layout 1
asset 5200
position 5570 5571 10240 20480
position 5570 5578 245760 20480
""")
elif args.mode == "string-field":
    fixture = samples / "Actor" / "StringFields.bf"
elif args.mode == "parameter-default":
    fixture = samples / "ControlFlow" / "Defaults.bf"
elif args.mode in ("function-authoring", "try-call-authoring", "widening", "bit-shift", "boolean", "remainder", "negate", "string", "string-ops", "enum-values"):
    fixture = samples / "Source" / "Answer.bf"
    shutil.copy2(fixture.with_suffix(".bflayout"), layout)
    if args.mode in ("function-authoring", "try-call-authoring"):
        shutil.copy2(samples / "ControlFlow" / "Defaults.bf", work / "Defaults.bf")
    entry = work / "Authoring.bfproj"
    entry.write_text('bitforge-project 1\nname "Function authoring smoke"\nsource-root "."\n')
elif args.mode == "native-authoring":
    graph = work / "GraphSource" / "Graph.bf"
    graph.parent.mkdir()
    layout = graph.with_suffix(".bflayout")
    fixture = work / "fixture.bf"
    fixture.write_text('''bitforge-source 2
asset 918273645001 class "Native picker smoke"
meta "native_base" "5501781180575623304"
graph 918273645002 function "Native overload picker"
  node 918273645003 "entry"
    pin 918273645004 exec-out "then" "" ""
    endpin
  endnode
  node 918273645005 "local"
    pin 918273645006 data-in "initial" "i32" "0"
    endpin
    pin 918273645007 data-out "value" "i32" ""
    endpin
  endnode
  node 918273645008 "return"
    pin 918273645009 exec-in "in" "" ""
    endpin
    pin 918273645010 data-in "value" "i32" ""
    endpin
  endnode
  edge 918273645007 918273645010
endgraph
''')
    module_directory = work / "ModuleDemo"
    module_directory.mkdir()
    shutil.copy2(samples / "ModuleDemo" / "NativeModule.cpp", module_directory / "NativeModule.cpp")
    entry = work / "NativePicker.bfproj"
    entry.write_text('bitforge-project 1\nname "Native picker smoke"\nsource-root "GraphSource"\nnative-module "SampleGameplay" "ModuleDemo/NativeModule.cpp"\n')
elif args.mode in ("macro-authoring", "macro-specialization"):
    fixture = samples / "Source" / "Answer.bf"
    shutil.copy2(fixture.with_suffix(".bflayout"), layout)
    entry = work / "MacroAuthoring.bfproj"
    entry.write_text('bitforge-project 1\nname "Macro authoring smoke"\nsource-root "."\n')
elif args.mode == "struct-values":
    fixture = samples / "Source" / "Answer.bf"
    shutil.copy2(fixture.with_suffix(".bflayout"), layout)
    entry = work / "Structs.bfproj"
    entry.write_text('bitforge-project 1\nname "Struct authoring smoke"\nsource-root "."\n')
elif args.mode == "recover-conversion":
    fixture = samples / "ControlFlow" / "Recover.bf"
    layout.write_text("""bitforge-layout 1
asset 3300
position 3341 3342 10240 20480
position 3341 3345 245760 20480
position 3341 3353 471040 20480
""")
    entry = work / "Recover.bfproj"
    entry.write_text('bitforge-project 1\nname "Recoverable conversion smoke"\nsource-root "."\n')
elif args.mode == "search":
    fixture = samples / "Source" / "Answer.bf"
    shutil.copy2(fixture.with_suffix(".bflayout"), layout)
    shutil.copy2(samples / "Source" / "FloatingPoint.bf", work / "Scale.bf")
    shutil.copy2(samples / "Actor" / "Boost.bf", work / "Boost.bf")
    entry = work / "Search.bfproj"
    entry.write_text('bitforge-project 1\nname "Search smoke"\nsource-root "."\n')
elif args.mode in ("hybrid", "browser"):
    fixture = samples / "EditorDemo" / "ConditionalBoost.bf"
    shutil.copy2(fixture.with_suffix(".bflayout"), layout)
    entry = work / "EditorDemo.bfproj"
    if args.mode == "browser":
        project_content = work / "ProjectContent"
        (project_content / "Nested").mkdir(parents=True)
        shutil.copy2(args.repo / "Content" / "terrain" / "base.jpg", project_content / "Referenced.jpg")
        shutil.copy2(samples / "Source" / "Answer.bf", project_content / "Answer.bf")
        nested_graph = (project_content / "Nested" / "NestedAnswer.bf")
        nested_graph.write_text((samples / "Source" / "Answer.bf").read_text().replace(
            "asset 100 ", "asset 900001 ", 1))
        entry.write_text('bitforge-project 2\nname "Editor smoke"\nsource-root "."\ncontent-root "ProjectContent"\nasset 777001 "ProjectContent/Referenced.jpg"\n')
    else:
        entry.write_text('bitforge-project 1\nname "Editor smoke"\nsource-root "."\n')
else:
    fixture = samples / "Actor" / "Boost.bf"
    layout.write_text("""bitforge-layout 1
asset 300
position 301 302 10240 20480
position 301 304 290816 20480
position 301 307 583680 20480
""")
shutil.copy2(fixture, graph)
if args.mode == "struct-pins":
    source = graph.read_text()
    source = source[:source.index("graph 5201")] + source[source.index("graph 5570"):]
    source = re.sub(r'    pin 558[1-4] .*?    endpin\n', '', source, flags=re.S)
    graph.write_text(re.sub(r'  edge 557[5-7] 558[2-4]\n', '', source))
if args.mode == "struct-reload":
    # Keep a reader running while the layout changes in the other asset.
    actor = graph.read_text()
    actor = re.sub(r'  node (5422|5427) "[^"]+"\n.*?  endnode\n', '', actor, flags=re.S)
    actor = re.sub(r'  edge (5426|5429) \d+\n', '', actor)
    graph.write_text(actor.replace("edge 5420 5428", "edge 5420 5432"))
if args.mode in ("function-authoring", "try-call-authoring", "widening", "bit-shift", "boolean", "remainder", "negate", "string", "string-ops", "enum-values"):
    result_type = {"function-authoring": "u32", "try-call-authoring": "u32", "widening": "i64", "bit-shift": "u64", "boolean": "bool",
                   "remainder": "i32", "negate": "i32", "string": "bool", "string-ops": "i32", "enum-values": "bool"}[args.mode]
    initial = "false" if result_type == "bool" else "42"
    graph.write_text(graph.read_text().replace('"i32" "42"', f'"{result_type}" "{initial}"'))
if args.mode == "struct-values":
    source = graph.read_text().replace("bitforge-source 2", "bitforge-source 4")
    declaration = 'member 5290 struct "Item" "" ""\n  meta "2" "Count:i32"\nendmember\n'
    source = source.replace("graph 101", declaration + "graph 101", 1)
    parameter = '    pin 107 data-out "count" "i32" ""\n      meta "index" "0"\n    endpin\n'
    graph.write_text(source.replace('  endnode\n  node 104', parameter + '  endnode\n  node 104', 1))
if args.mode == "enum-values":
    fixture = graph.read_text().replace("bitforge-source 2", "bitforge-source 3")
    declaration = 'member 4890 enum "State" "" ""\n  meta "123" "Idle"\n  meta "456" "Active"\nendmember\n'
    graph.write_text(fixture.replace("graph 101", declaration + "graph 101", 1))
if args.mode == "recover-conversion":
    original = graph.read_text()
    template = original[:original.index("graph 3301")] + original[original.index("graph 3341"):]
    template = re.sub(r'  node 3348 "try_convert"\n.*?  endnode\n', '', template, flags=re.S)
    template = re.sub(r'  edge (3343|3344|3351|3352) \d+\n', '', template)
    graph.write_text(template)
if args.mode == "batch-defaults":
    original = fixture.read_text()
    extra_graph = re.sub(r"\b(10[1-6])\b", lambda match: str(int(match[0]) + 100),
                         original[original.index("graph 101"):]).replace('"Answer"', '"Other"')
    batch_source = original + extra_graph
    graph.write_text(batch_source)
    with layout.open("a") as positions:
        positions.write("position 201 202 10240 20480\nposition 201 204 245760 20480\n")
if args.mode in ("merge-wires", "merge-dangling"):
    graph.write_text(ours_wiring)
env=dict(os.environ, SDL_VIDEODRIVER="x11",LD_LIBRARY_PATH=str(args.editor.parent))
env["XDG_CONFIG_HOME"] = str(work / "xdg")
if args.mode in ("debug","hybrid","browser","members","modes","search","cache","conditions","watches","diff","merge","merge-wires", "merge-dangling","rename","batch-defaults","unsigned","double","wide-integer","layout-persistence","main-shell","main-shell-graph-embedded","main-shell-compact","main-shell-browser-restore","main-shell-panel-restore","main-shell-layout-reset","main-shell-layout-recovery","main-shell-layout-migration","main-shell-docking","main-shell-center-docking","main-shell-output-log","main-shell-scene-overflow","parameter-default","function-authoring","try-call-authoring","native-authoring","widening","recover-conversion","bit-shift", "boolean", "remainder", "negate", "string", "string-ops", "string-field", "enum-values","enum-field", "struct-values", "struct-field", "struct-reload","nested-values", "struct-pins", "macro-authoring", "macro-specialization"):
    env["ASAN_OPTIONS"]="detect_leaks=0"
    env["UBSAN_OPTIONS"]="halt_on_error=1"
if args.mode in ("struct-field", "struct-reload", "nested-field"):
    # Choose an isolated destination for the editor’s normal Save Scene action.
    scene_path = work / "StructFields.wiscene"
    dialogs = work / "dialogs"
    dialogs.mkdir()
    choose_file = dialogs / "zenity"
    choose_file.write_text(
        '#!/bin/sh\nfor arg do\n    if [ "$arg" = "--save" ]; then\n'
        '        printf "%s\\n" "$BITFORGE_SMOKE_SCENE"\n        exit 0\n    fi\ndone\nexit 1\n'
    )
    choose_file.chmod(0o755)
    env["PATH"] = str(dialogs) + os.pathsep + env.get("PATH", os.defpath)
    env["XDG_SESSION_DESKTOP"] = "gnome"
    env["BITFORGE_SMOKE_SCENE"] = str(scene_path)
if args.mode == "browser":
    dialogs = work / "dialogs"
    dialogs.mkdir(exist_ok=True)
    xdg_open = dialogs / "xdg-open"
    xdg_open.write_text('#!/bin/sh\nprintf \'%s\\n\' "$1" > "$BITFORGE_REVEAL_CAPTURE"\n')
    xdg_open.chmod(0o755)
    env["PATH"] = str(dialogs) + os.pathsep + env.get("PATH", os.defpath)
    env["BITFORGE_REVEAL_CAPTURE"] = str(work / "revealed-path.txt")
log=work/"editor.log"
command=[str(args.editor),"vulkan","alwaysactive"]
if args.mode not in ("main-shell", "main-shell-graph-embedded", "main-shell-compact", "main-shell-browser-restore", "main-shell-panel-restore", "main-shell-layout-reset", "main-shell-layout-recovery", "main-shell-layout-migration", "main-shell-docking", "main-shell-center-docking", "main-shell-output-log", "main-shell-scene-overflow"):
    command.append(str(entry))
if os.environ.get("BITFORGE_EDITOR_GDB"):
    command=["gdb","--quiet","--batch","-ex","run","-ex","thread apply all bt","--args",*command]
window=None
graceful_shutdown=False
with log.open("w") as output:
    editor=subprocess.Popen(command,cwd=work,env=env,stdout=output,stderr=output)
    try:
        window=wait_for(find_window)
        # SDL can publish its title before X11 maps the window. Wait until the
        # real top-level window is viewable before requesting input focus.
        def editor_window_is_viewable():
            attributes = XWindowAttributes()
            return bool(get_window_attributes(display,window,c.byref(attributes))) and attributes.map_state == 2
        wait_for(editor_window_is_viewable)
        raise_window(display,window)
        focus(display,window,1,0)
        flush(display)
        offset_x,offset_y=I(),I()
        child=W()
        translate(display,window,root,0,0,c.byref(offset_x),c.byref(offset_y),c.byref(child))
        geometry_root,geometry_x,geometry_y= W(),I(),I()
        window_width,window_height,border_width,window_depth=U(),U(),U(),U()
        assert get_geometry(display,window,c.byref(geometry_root),c.byref(geometry_x),c.byref(geometry_y),
                            c.byref(window_width),c.byref(window_height),c.byref(border_width),c.byref(window_depth))
        scale_x=window_width.value/window_base_width
        # SDL's HiDPI scale is uniform; the window can keep extra vertical
        # space when its logical aspect ratio differs from the UI layout.
        scale_y=scale_x
        logical_height=window_height.value/scale_x
        sidebar_height_scale=max(0.0,min(1.0,(logical_height-36-50-38)/648))
        def click_rail(x,y):
            # The workspace compresses right-rail content vertically to fit
            # short windows. Keep workflow coordinates in the original 1280x
            # layout and apply the same transform as GraphWorkspace.
            transformed_y=round(50+(y-50)*sidebar_height_scale)
            click(x,transformed_y)
        def text():
            return log.read_text(errors="replace")
        def see(s):
            wait_for(lambda: s in text() or editor.poll() is not None)
            assert s in text(), "editor exited before " + s
        def capture(name):
            subprocess.run(["import","-window",hex(window),str(work/name)],check=True)
        def pixel_rgb(path, x, y):
            pixel=subprocess.run(
                ["convert",str(path),"-format",f"%[pixel:p{{{x},{y}}}]","info:"],
                check=True,text=True,capture_output=True).stdout
            channels=[int(value) for value in re.findall(r"\d+",pixel)]
            assert len(channels)>=3, "ImageMagick did not return an RGB pixel"
            return tuple(channels[:3])
        see("BitForge Engine Initialized")
        time.sleep(1)
        capture("graph.png")
        if args.mode == "main-shell-scene-overflow":
            for _ in range(12):
                keyboard("f", alt=True)  # File menu.
                keyboard("Down")  # New Scene.
                keyboard("Return")
            time.sleep(.5)
            move_pointer(1500,500)
            capture("main-scene-overflow.png")
            comparison = subprocess.run(
                ["compare", "-metric", "AE", "-crop", "1000x38+0+24",
                 str(work / "graph.png"), str(work / "main-scene-overflow.png"), "null:"],
                text=True, capture_output=True)
            assert float(comparison.stderr.strip().split()[0]) > 1000, \
                "creating many scenes did not replace overflowing tabs with the scene picker"

            click(780,41)  # Open the scene picker beside the visible tabs.
            time.sleep(.3)
            capture("main-scene-overflow-menu.png")
            comparison = subprocess.run(
                ["compare", "-metric", "AE", "-crop", "360x500+650+24",
                 str(work / "main-scene-overflow.png"), str(work / "main-scene-overflow-menu.png"), "null:"],
                text=True, capture_output=True)
            assert float(comparison.stderr.strip().split()[0]) > 1000, \
                "the overflow scene picker did not open its native scene list"

            keyboard("Down")  # Wrap from the last scene to the first stable scene ID.
            keyboard("Return")
            time.sleep(.3)
            move_pointer(1500,500)
            capture("main-scene-overflow-first-selected.png")
            comparison = subprocess.run(
                ["compare", "-metric", "AE", "-crop", "1000x38+0+24",
                 str(work / "main-scene-overflow.png"), str(work / "main-scene-overflow-first-selected.png"), "null:"],
                text=True, capture_output=True)
            assert float(comparison.stderr.strip().split()[0]) > 1000, \
                "selecting the first overflow item did not reveal its scene tab"

            click(780,41)
            keyboard("Up")  # Return to the last scene from the first list item.
            keyboard("Return")
            time.sleep(.3)
            move_pointer(1500,500)
            capture("main-scene-overflow-last-restored.png")
            comparison = subprocess.run(
                ["compare", "-metric", "AE", "-crop", "1000x38+0+24",
                 str(work / "main-scene-overflow-first-selected.png"),
                 str(work / "main-scene-overflow-last-restored.png"), "null:"],
                text=True, capture_output=True)
            assert float(comparison.stderr.strip().split()[0]) > 1000, \
                "selecting the last overflow item did not bring its scene tab back into view"
        elif args.mode=="main-shell-graph-embedded":
            click(32,10) # File > most recent scene.
            click(110,194)
            see("[Editor] finished loading model: " + str(recent_scene))
            move_pointer(1590,890)
            time.sleep(.3)
            capture("scene-shell.png")

            keyboard("F8")
            time.sleep(.5)
            move_pointer(1590,890)
            capture("graph-embedded.png")
            comparison = subprocess.run(
                ["compare", "-metric", "AE", "-crop", "1260x538+0+82",
                 str(work / "scene-shell.png"), str(work / "graph-embedded.png"), "null:"],
                text=True, capture_output=True)
            assert float(comparison.stderr.strip().split()[0]) > 1000, \
                "opening the graph workspace did not replace the central viewport content"
            comparison = subprocess.run(
                ["compare", "-metric", "AE", "-crop", "1600x82+0+0",
                 str(work / "scene-shell.png"), str(work / "graph-embedded.png"), "null:"],
                text=True, capture_output=True)
            assert float(comparison.stderr.strip().split()[0]) < 1000, \
                "opening the graph workspace obscured the shared editor header"

            # Open the temporary graph from the embedded native controls, then
            # pan its canvas to verify viewport-relative pointer coordinates.
            click(130,105)
            keyboard("a",control=True)
            type_text("Graph.bf")
            click(44,145)
            time.sleep(.5)
            move_pointer(1590,890)
            capture("graph-document-embedded.png")
            comparison = subprocess.run(
                ["compare", "-metric", "AE", "-crop", "1000x440+0+172",
                 str(work / "graph-embedded.png"), str(work / "graph-document-embedded.png"), "null:"],
                text=True, capture_output=True)
            assert float(comparison.stderr.strip().split()[0]) > 1000, \
                "the embedded Open control did not load the graph document"

            click(150,260) # Select the visible entry node through the embedded canvas.
            move_pointer(1590,890)
            capture("graph-document-selected.png")
            comparison = subprocess.run(
                ["compare", "-metric", "AE", "-crop", "1000x440+0+172",
                 str(work / "graph-document-embedded.png"), str(work / "graph-document-selected.png"), "null:"],
                text=True, capture_output=True)
            assert float(comparison.stderr.strip().split()[0]) > 100, \
                "the embedded graph canvas did not select a node"

            wheel(150,260,1)
            move_pointer(1590,890)
            capture("graph-document-zoomed.png")
            comparison = subprocess.run(
                ["compare", "-metric", "AE", "-crop", "1000x440+0+172",
                 str(work / "graph-document-selected.png"), str(work / "graph-document-zoomed.png"), "null:"],
                text=True, capture_output=True)
            assert float(comparison.stderr.strip().split()[0]) > 1000, \
                "the embedded graph canvas did not zoom under the mouse wheel"

            wheel(150,260,-1)
            move_pointer(1590,890)
            capture("graph-document-zoom-restored.png")
            comparison = subprocess.run(
                ["compare", "-metric", "AE", "-crop", "1000x440+0+172",
                 str(work / "graph-document-selected.png"), str(work / "graph-document-zoom-restored.png"), "null:"],
                text=True, capture_output=True)
            assert float(comparison.stderr.strip().split()[0]) < 100, \
                "the embedded graph canvas did not restore its zoom level"

            pan((500,350),(560,400))
            capture("graph-document-panned.png")
            comparison = subprocess.run(
                ["compare", "-metric", "AE", "-crop", "1000x440+0+172",
                 str(work / "graph-document-embedded.png"), str(work / "graph-document-panned.png"), "null:"],
                text=True, capture_output=True)
            assert float(comparison.stderr.strip().split()[0]) > 1000, \
                "the embedded graph canvas did not respond to a middle-button pan"

            # The main shell remains interactive while the graph is in the viewport.
            click(140,10) # Window menu.
            click(140,116) # Content Browser.
            time.sleep(.4)
            move_pointer(1590,890)
            capture("graph-with-content-browser.png")
            comparison = subprocess.run(
                ["compare", "-metric", "AE", "-crop", "1600x280+0+620",
                 str(work / "graph-embedded.png"), str(work / "graph-with-content-browser.png"), "null:"],
                text=True, capture_output=True)
            assert float(comparison.stderr.strip().split()[0]) > 1000, \
                "the shared Window menu could not open Content Browser over an active graph document"

            click(50,42) # Switch to the open scene document tab.
            time.sleep(.4)
            move_pointer(1590,890)
            capture("scene-restored.png")
            comparison = subprocess.run(
                ["compare", "-metric", "AE", "-crop", "1260x538+0+82",
                 str(work / "scene-shell.png"), str(work / "scene-restored.png"), "null:"],
                text=True, capture_output=True)
            assert float(comparison.stderr.strip().split()[0]) > 1000, \
                "the scene document tab did not restore the scene viewport"

            click(205,42) # Return to the graph document tab.
            time.sleep(.4)
            capture("graph-tab-restored.png")
            comparison = subprocess.run(
                ["compare", "-metric", "AE", "-crop", "900x400+0+180",
                 str(work / "graph-document-panned.png"), str(work / "graph-tab-restored.png"), "null:"],
                text=True, capture_output=True)
            assert float(comparison.stderr.strip().split()[0]) < 100, \
                "the graph document tab did not restore its open graph"

            click(1060,308) # Add a node so the graph document becomes dirty.
            time.sleep(.4)
            capture("graph-tab-dirty.png")
            comparison = subprocess.run(
                ["compare", "-metric", "AE", "-crop", "155x26+132+29",
                 str(work / "graph-tab-restored.png"), str(work / "graph-tab-dirty.png"), "null:"],
                text=True, capture_output=True)
            assert float(comparison.stderr.strip().split()[0]) > 2, \
                "the graph document tab did not show its dirty marker"

            click(304,42) # Close the graph tab.
            time.sleep(.3)
            capture("graph-close-prompt.png")
            comparison = subprocess.run(
                ["compare", "-metric", "AE", str(work / "graph-tab-dirty.png"),
                 str(work / "graph-close-prompt.png"), "null:"], text=True, capture_output=True)
            assert float(comparison.stderr.strip().split()[0]) > 10000, \
                "closing a dirty graph did not show the native save prompt"

            keyboard("Escape") # A modal Escape must cancel without reaching the graph canvas.
            time.sleep(.3)
            capture("graph-close-escape.png")
            comparison = subprocess.run(
                ["compare", "-metric", "AE", "-crop", "1000x440+0+172",
                 str(work / "graph-tab-dirty.png"), str(work / "graph-close-escape.png"), "null:"],
                text=True, capture_output=True)
            assert float(comparison.stderr.strip().split()[0]) < 1000, \
                "Escape did not cancel the dirty graph close and preserve its document"

            click(304,42)
            time.sleep(.3)
            click(934,477) # Cancel and keep the graph open.
            time.sleep(.3)
            capture("graph-close-cancelled.png")
            comparison = subprocess.run(
                ["compare", "-metric", "AE", "-crop", "1000x440+0+172",
                 str(work / "graph-tab-dirty.png"), str(work / "graph-close-cancelled.png"), "null:"],
                text=True, capture_output=True)
            assert float(comparison.stderr.strip().split()[0]) < 1000, \
                "cancelling the graph close prompt did not keep the graph document open"

            unsaved_source = graph.read_text()
            click(304,42)
            time.sleep(.3)
            click(642,477) # Save and close the graph document.
            time.sleep(.5)
            saved_source = graph.read_text()
            assert saved_source != unsaved_source, "the graph close prompt's Save action did not write the graph"

            keyboard("F8") # Reopen the graph workspace and the saved graph.
            time.sleep(.3)
            click(130,105)
            keyboard("a",control=True)
            type_text("Graph.bf")
            click(44,145)
            time.sleep(.5)
            click(1060,308) # Make a second unsaved edit.
            time.sleep(.4)
            click(304,42)
            time.sleep(.3)
            click(788,477) # Discard only the second edit.
            time.sleep(.5)
            assert graph.read_text() == saved_source, \
                "Discard changed the saved graph source"
            move_pointer(1590,890)
            capture("scene-after-graph-close.png")
            comparison = subprocess.run(
                ["compare", "-metric", "AE", "-crop", "1260x538+0+82",
                 str(work / "scene-shell.png"), str(work / "scene-after-graph-close.png"), "null:"],
                text=True, capture_output=True)
            assert float(comparison.stderr.strip().split()[0]) > 1000, \
                "closing the graph document did not return the viewport to the scene"
        elif args.mode=="main-shell":
            click(140,10) # Window menu
            click(140,116) # Content Browser
            time.sleep(.5)
            capture("main-content-browser.png")
            comparison = subprocess.run(
                ["compare", "-metric", "AE", str(work / "graph.png"),
                 str(work / "main-content-browser.png"), "null:"],
                text=True, capture_output=True)
            assert float(comparison.stderr.strip().split()[0]) > 1000, \
                "pointer activation of Window > Content Browser did not open the panel"
            click(140,10)
            click(140,116) # Close the Content Browser before keyboard navigation.
            keyboard("h",alt=True) # Open Help without the pointer.
            keyboard("Down")
            keyboard("Return")
            time.sleep(.3)
            capture("main-about.png")
            comparison = subprocess.run(
                ["compare", "-metric", "AE", str(work / "graph.png"),
                 str(work / "main-about.png"), "null:"],
                text=True, capture_output=True)
            assert float(comparison.stderr.strip().split()[0]) > 1000, \
                "keyboard activation of Help > About did not open the About window"
            keyboard("F10")
            for _ in range(4):
                keyboard("Right")
            keyboard("Down")
            keyboard("Return")
            time.sleep(.3)
            capture("main-about-closed.png")
            comparison = subprocess.run(
                ["compare", "-metric", "AE", str(work / "main-about.png"),
                 str(work / "main-about-closed.png"), "null:"],
                text=True, capture_output=True)
            assert float(comparison.stderr.strip().split()[0]) > 1000, \
                "F10, left/right menu switching, and Enter did not close the About window"
            click(32,10) # File > most recent scene.
            click(110,194)
            see("[Editor] finished loading model: " + str(recent_scene))
            time.sleep(.5)
            move_pointer(1000,700)
            capture("main-recent-scene-loaded.png")
            click(1390,138) # Select Suzanne from the native Scene Outliner.
            time.sleep(.4)
            move_pointer(1000,700)
            capture("main-recent-scene-selected.png")
            comparison = subprocess.run(
                ["compare", "-metric", "AE", "-crop", "330x220+1265+392",
                 str(work / "main-recent-scene-loaded.png"),
                 str(work / "main-recent-scene-selected.png"), "null:"],
                text=True, capture_output=True)
            assert float(comparison.stderr.strip().split()[0]) > 1000, \
                "selecting an entity in Scene Outliner did not update the Details panel"
            click(1370,402) # Filter Details by component section name.
            type_text("tRaNsFoRm")
            time.sleep(.4)
            move_pointer(1000,500)
            capture("main-details-filter-transform.png")
            comparison = subprocess.run(
                ["compare", "-metric", "AE", "-crop", "330x170+1265+425",
                 str(work / "main-recent-scene-selected.png"),
                 str(work / "main-details-filter-transform.png"), "null:"],
                text=True, capture_output=True)
            assert float(comparison.stderr.strip().split()[0]) > 1000, \
                "case-insensitive Details filtering did not narrow the component sections"
        elif args.mode=="main-shell-output-log":
            keyboard("w",alt=True) # Open Window menu, then choose Output Log by its label.
            capture("main-window-menu.png")
            for _ in range(5): keyboard("Down")
            capture("main-window-menu-output-selected.png")
            keyboard("Return")
            time.sleep(.5)
            move_pointer(800,500) # Keep hover state stable across panel comparisons.
            capture("main-output-log.png")
            comparison = subprocess.run(
                ["compare", "-metric", "AE", "-crop", "1260x280+0+620", str(work / "graph.png"),
                 str(work / "main-output-log.png"), "null:"],
                text=True, capture_output=True)
            assert float(comparison.stderr.strip().split()[0]) > 1000, \
                "Window > Output Log did not open the native bottom panel"
            click(80,634) # Switch to the native Content Browser tab.
            time.sleep(.3)
            capture("main-content-browser-tab.png")
            comparison = subprocess.run(
                ["compare", "-metric", "AE", str(work / "main-output-log.png"),
                 str(work / "main-content-browser-tab.png"), "null:"],
                text=True, capture_output=True)
            assert float(comparison.stderr.strip().split()[0]) > 1000, \
                "the Content Browser dock tab did not switch the visible panel"
            click(228,634) # Return to Output Log through the native tab strip.
            time.sleep(.3)
            move_pointer(800,500)
            capture("main-output-log-tab-restored.png")
            comparison = subprocess.run(
                ["compare", "-metric", "AE", "-crop", "1260x252+0+648",
                 str(work / "main-output-log.png"),
                 str(work / "main-output-log-tab-restored.png"), "null:"],
                text=True, capture_output=True)
            assert float(comparison.stderr.strip().split()[0]) < 1000, \
                "the Output Log dock tab did not restore the visible panel"

            move_pointer(800,500) # Keep keyboard focus in the scene workspace, outside native widgets.
            keyboard("Tab", control=True)
            time.sleep(.3)
            capture("main-content-browser-keyboard-tab.png")
            comparison = subprocess.run(
                ["compare", "-metric", "AE", "-crop", "1260x252+0+648",
                 str(work / "main-output-log-tab-restored.png"),
                 str(work / "main-content-browser-keyboard-tab.png"), "null:"],
                text=True, capture_output=True)
            assert float(comparison.stderr.strip().split()[0]) > 1000, \
                "Ctrl+Tab did not activate the next native bottom panel"

            keyboard("Tab", control=True, shift=True)
            time.sleep(.3)
            capture("main-output-log-keyboard-tab.png")
            comparison = subprocess.run(
                ["compare", "-metric", "AE", "-crop", "1260x252+0+648",
                 str(work / "main-content-browser-keyboard-tab.png"),
                 str(work / "main-output-log-keyboard-tab.png"), "null:"],
                text=True, capture_output=True)
            assert float(comparison.stderr.strip().split()[0]) > 1000, \
                "Ctrl+Shift+Tab did not activate the previous native bottom panel"

            drag((228,634), (40,634)) # Move Output Log before Content Browser in the tab stack.
            time.sleep(.3)
            move_pointer(800,500)
            capture("main-output-log-tabs-reordered.png")
            comparison = subprocess.run(
                ["compare", "-metric", "AE", "-crop", "300x28+0+620",
                 str(work / "main-output-log-tab-restored.png"),
                 str(work / "main-output-log-tabs-reordered.png"), "null:"],
                text=True, capture_output=True)
            assert float(comparison.stderr.strip().split()[0]) > 100, \
                "dragging Output Log did not reorder the native bottom tabs"

            drag_cancel((60,634), (240,634)) # Escape cancels a pending reorder.
            time.sleep(.2)
            move_pointer(800,500)
            capture("main-output-log-tabs-reorder-cancelled.png")
            comparison = subprocess.run(
                ["compare", "-metric", "AE", "-crop", "300x28+0+620",
                 str(work / "main-output-log-tabs-reordered.png"),
                 str(work / "main-output-log-tabs-reorder-cancelled.png"), "null:"],
                text=True, capture_output=True)
            assert float(comparison.stderr.strip().split()[0]) < 1000, \
                "Escape did not cancel the pending bottom-tab reorder"

            drag((60,634), (240,634)) # Move Output Log after Content Browser.
            time.sleep(.3)
            move_pointer(800,500)
            capture("main-output-log-tabs-restored-order.png")
            comparison = subprocess.run(
                ["compare", "-metric", "AE", "-crop", "300x28+0+620",
                 str(work / "main-output-log-tabs-reordered.png"),
                 str(work / "main-output-log-tabs-restored-order.png"), "null:"],
                text=True, capture_output=True)
            assert float(comparison.stderr.strip().split()[0]) > 100, \
                "dragging Output Log to the other slot did not reorder the native tabs"

            drag((228,634), (40,634)) # Move Output Log before Content Browser again.
            time.sleep(.3)
            move_pointer(800,500)
            capture("main-output-log-tabs-reordered-again.png")
            comparison = subprocess.run(
                ["compare", "-metric", "AE", "-crop", "300x28+0+620",
                 str(work / "main-output-log-tabs-reordered.png"),
                 str(work / "main-output-log-tabs-reordered-again.png"), "null:"],
                text=True, capture_output=True)
            assert float(comparison.stderr.strip().split()[0]) < 1000, \
                "dragging Output Log back to the first slot did not restore tab order"

            click(1165,692) # Copy before resizing, within the scene workspace's dock width.
            clipboard_result = subprocess.run(["xclip", "-selection", "clipboard", "-o"],
                                              capture_output=True, timeout=5)
            assert clipboard_result.returncode == 0, \
                "Output Log Copy did not publish clipboard text: " + clipboard_result.stderr.decode(errors="replace")
            assert b"Created GraphicsDevice_Vulkan" in clipboard_result.stdout, \
                "Output Log Copy did not place the visible backlog text on the clipboard"

            drag((800, 619), (800, 581)) # Resize the bottom dock split above its tab strip.
            time.sleep(.3)
            capture("main-output-log-resized.png")

            click(600,654) # Search within visible backlog messages.
            type_text("Created GraphicsDevice")
            time.sleep(.3)
            capture("main-output-log-search.png")
            comparison = subprocess.run(
                ["compare", "-metric", "AE", str(work / "main-output-log-resized.png"),
                 str(work / "main-output-log-search.png"), "null:"],
                text=True, capture_output=True)
            assert float(comparison.stderr.strip().split()[0]) > 100, \
                "Output Log message search did not filter the visible entries"

            keyboard("a",control=True)
            keyboard("BackSpace")
            time.sleep(.3)
            capture("main-output-log-search-cleared.png")
            click(281,654) # Hide the informational entries with the Errors filter.
            time.sleep(.3)
            capture("main-output-log-errors-only.png")
            comparison = subprocess.run(
                ["compare", "-metric", "AE", str(work / "main-output-log-search-cleared.png"),
                 str(work / "main-output-log-errors-only.png"), "null:"],
                text=True, capture_output=True)
            assert float(comparison.stderr.strip().split()[0]) > 100, \
                "Output Log severity filter did not update the visible entries"
            click(281,654) # Restore the Errors filter before clearing the backlog.

            click(1220,654) # Clear button after the panel was resized upward.
            time.sleep(.3)
            capture("main-output-log-cleared.png")
            comparison = subprocess.run(
                ["compare", "-metric", "AE", str(work / "main-output-log-resized.png"),
                 str(work / "main-output-log-cleared.png"), "null:"],
                text=True, capture_output=True)
            assert float(comparison.stderr.strip().split()[0]) > 100, \
                "Output Log Clear did not refresh the visible entry list"

            click(140,10) # Window menu.
            click(220,154) # Close Output Log through the native menu item.
            time.sleep(.3)
            saved_layout = (work / "config.ini").read_text()
            assert re.search(r"(?m)^output_log\.visible\s*=\s*false$", saved_layout), \
                "closing Output Log did not persist its visibility"
            capture("main-output-log-closed.png")

            keyboard("w",alt=True) # Reopen Output Log; its tab order must survive closing its stack.
            for _ in range(5): keyboard("Down")
            keyboard("Return")
            time.sleep(.3)
            move_pointer(800,500)
            capture("main-output-log-tabs-restored-after-close.png")
            comparison = subprocess.run(
                ["compare", "-metric", "AE", "-crop", "300x28+0+582",
                 str(work / "main-output-log-resized.png"),
                 str(work / "main-output-log-tabs-restored-after-close.png"), "null:"],
                text=True, capture_output=True)
            assert float(comparison.stderr.strip().split()[0]) < 1000, \
                "reordered bottom tabs did not survive closing and reopening the stack"
            click(140,10) # Window menu.
            click(220,154) # Close Output Log for the final visibility assertion.
            time.sleep(.3)
        elif args.mode in ("main-shell-compact", "main-shell-browser-restore"):
            click(48,68) # Open the More overflow on the responsive third header row.
            time.sleep(.3)
            capture("main-overflow-open.png")
            comparison = subprocess.run(
                ["compare", "-metric", "AE", str(work / "graph.png"),
                 str(work / "main-overflow-open.png"), "null:"],
                text=True, capture_output=True)
            assert float(comparison.stderr.strip().split()[0]) > 1000, \
                "compact header did not open its native toolbar overflow menu"
            click(100,174) # More > Content Browser.
            time.sleep(.5)
            capture("main-overflow-browser.png")
            comparison = subprocess.run(
                ["compare", "-metric", "AE", str(work / "graph.png"),
                 str(work / "main-overflow-browser.png"), "null:"],
                text=True, capture_output=True)
            assert float(comparison.stderr.strip().split()[0]) > 1000, \
                "compact toolbar overflow did not open Content Browser"
            if args.mode == "main-shell-compact":
                drag((480,541),(480,460)) # Resize the Content Browser from its native top edge.
                time.sleep(.3)
                capture("main-browser-resized.png")
                comparison = subprocess.run(
                    ["compare", "-metric", "AE", str(work / "main-overflow-browser.png"),
                     str(work / "main-browser-resized.png"), "null:"],
                    text=True, capture_output=True)
                assert float(comparison.stderr.strip().split()[0]) > 1000, \
                    "Content Browser top edge did not resize its dock area"
                click(140,10) # Window menu.
                click(140,68) # Hide Scene Outliner while leaving Details open.
                time.sleep(.3)
                capture("main-components-hidden.png")
                comparison = subprocess.run(
                    ["compare", "-metric", "AE", str(work / "main-browser-resized.png"),
                     str(work / "main-components-hidden.png"), "null:"],
                    text=True, capture_output=True)
                assert float(comparison.stderr.strip().split()[0]) > 1000, \
                    "Window > Scene Outliner did not hide its independent panel"
                click(140,10)
                click(140,92) # Hide Details independently.
                time.sleep(.3)
                capture("main-details-hidden.png")
                comparison = subprocess.run(
                    ["compare", "-metric", "AE", str(work / "main-components-hidden.png"),
                     str(work / "main-details-hidden.png"), "null:"],
                    text=True, capture_output=True)
                assert float(comparison.stderr.strip().split()[0]) > 1000, \
                    "Window > Details did not hide its independent panel"
            else:
                pixel = subprocess.run(
                    ["convert", str(work / "main-overflow-browser.png"), "-format",
                     "%[pixel:p{10,500}]", "info:"], check=True, text=True, capture_output=True).stdout
                rgb = [int(value) for value in re.findall(r"\d+", pixel)]
                assert len(rgb) >= 3 and sum(rgb[:3]) < 100, \
                    "saved Content Browser height was not restored at startup"
        elif args.mode == "main-shell-panel-restore":
            pixel = subprocess.run(
                ["convert", str(work / "graph.png"), "-format",
                 f"%[pixel:p{{10,{window_base_height - 364}}}]", "info:"], check=True, text=True, capture_output=True).stdout
            rgb = [int(value) for value in re.findall(r"\d+", pixel)]
            assert len(rgb) >= 3 and sum(rgb[:3]) > 150, \
                "Content Browser configured as visible did not open during startup restore"
            click(140,10) # Inspect restored visibility labels in the native Window menu.
            time.sleep(.2)
            capture("main-window-layout-restore-menu.png")
            keyboard("Escape")
        elif args.mode == "main-shell-layout-reset":
            click(140,10) # Window menu.
            click(140,142) # Reset Main Layout.
            time.sleep(.3)
            capture("main-layout-reset.png")
            comparison = subprocess.run(
                ["compare", "-metric", "AE", str(work / "graph.png"),
                 str(work / "main-layout-reset.png"), "null:"],
                text=True, capture_output=True)
            assert float(comparison.stderr.strip().split()[0]) > 1000, \
                "Window > Reset Main Layout did not restore a visible default workspace"
            click(140,10)
            click(140,68) # Hide only Scene Outliner.
            time.sleep(.3)
            capture("main-layout-outliner-hidden.png")
            comparison = subprocess.run(
                ["compare", "-metric", "AE", str(work / "main-layout-reset.png"),
                 str(work / "main-layout-outliner-hidden.png"), "null:"],
                text=True, capture_output=True)
            assert float(comparison.stderr.strip().split()[0]) > 1000, \
                "hiding Scene Outliner also hid Details or left the layout unchanged"
            click(140,10)
            click(140,68) # Restore Scene Outliner.
            time.sleep(.3)
            click(140,10)
            click(140,92) # Hide only Details.
            time.sleep(.3)
            capture("main-layout-details-hidden.png")
            comparison = subprocess.run(
                ["compare", "-metric", "AE", str(work / "main-layout-reset.png"),
                 str(work / "main-layout-details-hidden.png"), "null:"],
                text=True, capture_output=True)
            assert float(comparison.stderr.strip().split()[0]) > 1000, \
                "hiding Details also hid Scene Outliner or left the layout unchanged"
            click(140,10)
            click(140,92) # Restore Details.
            time.sleep(.3)
            click(140,10)
            click(140,142) # Reset again after independent panel changes.
            time.sleep(.3)
            click(140,10)
            time.sleep(.2)
            capture("main-layout-reset-menu.png")
            keyboard("Escape")
        elif args.mode == "main-shell-layout-recovery":
            pixel = subprocess.run(
                ["convert", str(work / "graph.png"), "-format",
                 f"%[pixel:p{{10,{window_base_height - 364}}}]", "info:"], check=True, text=True, capture_output=True).stdout
            rgb = [int(value) for value in re.findall(r"\d+", pixel)]
            assert len(rgb) >= 3 and sum(rgb[:3]) > 150, \
                "Content Browser did not open after rejecting a malformed main dock layout"
            click(140,10) # The recovered default keeps the native Window menu available.
            time.sleep(.2)
            capture("main-layout-recovery-menu.png")
            keyboard("Escape")
        elif args.mode == "main-shell-docking":
            source = (400,60)
            target = (1100,760)
            move_pointer(1400,500)
            capture("main-dock-stable-baseline.png")
            preview_samples=((700,700),(700,750),(900,750),(1100,700),(1100,750))
            baseline_colors=[pixel_rgb(work/"main-dock-stable-baseline.png",*point) for point in preview_samples]
            baseline_blue_bias=sum(blue-red for red,green,blue in baseline_colors)/len(baseline_colors)
            motion(display,-1,offset_x.value+round(source[0]*scale_x),offset_y.value+round(source[1]*scale_y),0)
            button(display,1,1,0)
            flush(display)
            time.sleep(.15)
            motion(display,-1,offset_x.value+round(target[0]*scale_x),offset_y.value+round(target[1]*scale_y),0)
            flush(display)
            time.sleep(.25)
            capture("main-dock-edge-preview.png")
            preview_colors=[pixel_rgb(work/"main-dock-edge-preview.png",*point) for point in preview_samples]
            preview_blue_bias=sum(blue-red for red,green,blue in preview_colors)/len(preview_colors)
            assert preview_blue_bias-baseline_blue_bias > 20, \
                "dragging the scene viewport did not preview a valid edge dock"
            keyboard("Escape")
            button(display,1,0,0)
            flush(display)
            time.sleep(.2)
            move_pointer(1400,500)
            capture("main-dock-edge-cancelled.png")
            cancelled_colors=[pixel_rgb(work/"main-dock-edge-cancelled.png",*point) for point in preview_samples]
            cancelled_blue_bias=sum(blue-red for red,green,blue in cancelled_colors)/len(cancelled_colors)
            assert preview_blue_bias-cancelled_blue_bias > 20, \
                "Escape did not clear the edge preview and restore the panel"

            motion(display,-1,offset_x.value+round(source[0]*scale_x),offset_y.value+round(source[1]*scale_y),0)
            button(display,1,1,0)
            flush(display)
            time.sleep(.15)
            motion(display,-1,offset_x.value+round(target[0]*scale_x),offset_y.value+round(target[1]*scale_y),0)
            flush(display)
            time.sleep(.25)
            focus(display,root,1,0)
            flush(display)
            time.sleep(.25)
            focus(display,window,1,0)
            raise_window(display,window)
            flush(display)
            time.sleep(.2)
            button(display,1,0,0)
            flush(display)
            time.sleep(.2)
            move_pointer(1400,500)
            capture("main-dock-focus-cancelled.png")
            focus_cancelled_colors=[pixel_rgb(work/"main-dock-focus-cancelled.png",*point) for point in preview_samples]
            focus_cancelled_blue_bias=sum(blue-red for red,green,blue in focus_cancelled_colors)/len(focus_cancelled_colors)
            assert preview_blue_bias-focus_cancelled_blue_bias > 20, \
                "losing Editor focus did not cancel the pending viewport dock"

            drag(source,target)
            time.sleep(.3)
            move_pointer(1400,500)
            capture("main-dock-edge-committed.png")
            comparison = subprocess.run(
                ["compare", "-metric", "AE", "-crop", "1260x850+0+50",
                 str(work / "graph.png"), str(work / "main-dock-edge-committed.png"), "null:"],
                text=True, capture_output=True)
            assert float(comparison.stderr.strip().split()[0]) > 1000, \
                "dropping the scene viewport on the Content Browser edge did not split the workspace"

            drag_cancel((630,700),(700,700)) # Escape must restore the saved split fraction.
            move_pointer(1400,500)
            capture("main-dock-splitter-cancelled.png")
            comparison = subprocess.run(
                ["compare", "-metric", "AE", "-crop", "700x300+560+590",
                 str(work / "main-dock-edge-committed.png"),
                 str(work / "main-dock-splitter-cancelled.png"), "null:"],
                text=True, capture_output=True)
            assert float(comparison.stderr.strip().split()[0]) < 1000, \
                "Escape changed the inspector while cancelling a dock splitter drag"

            motion(display,-1,offset_x.value+round(630*scale_x),offset_y.value+round(700*scale_y),0)
            button(display,1,1,0)
            flush(display)
            time.sleep(.15)
            motion(display,-1,offset_x.value+round(700*scale_x),offset_y.value+round(700*scale_y),0)
            flush(display)
            time.sleep(.15)
            focus(display,root,1,0)
            flush(display)
            time.sleep(.25)
            focus(display,window,1,0)
            raise_window(display,window)
            flush(display)
            time.sleep(.2)
            button(display,1,0,0)
            flush(display)
            time.sleep(.2)
            move_pointer(1400,500)
            capture("main-dock-splitter-focus-cancelled.png")
            comparison = subprocess.run(
                ["compare", "-metric", "AE", "-crop", "700x300+560+590",
                 str(work / "main-dock-edge-committed.png"),
                 str(work / "main-dock-splitter-focus-cancelled.png"), "null:"],
                text=True, capture_output=True)
            assert float(comparison.stderr.strip().split()[0]) < 1000, \
                "losing Editor focus did not restore the dock splitter"

            drag((630,700),(760,700))
            move_pointer(1400,500)
            capture("main-dock-splitter-resized.png")
            comparison = subprocess.run(
                ["compare", "-metric", "AE", "-crop", "1260x850+0+50",
                 str(work / "main-dock-edge-committed.png"),
                 str(work / "main-dock-splitter-resized.png"), "null:"],
                text=True, capture_output=True)
            assert float(comparison.stderr.strip().split()[0]) > 1000, \
                "dragging the main dock splitter did not resize the adjacent panels"

            close_window(window)
            editor.wait(15)
            assert editor.returncode == 0, "first docking editor process did not shut down cleanly"
            graceful_shutdown=True
            window=None
            saved_layout=(work/"config.ini").read_text()
            assert re.search(r"(?m)^main_dock_customized\s*=\s*true$",saved_layout), \
                "custom main dock state was not saved before restart"
            editor=subprocess.Popen(command,cwd=work,env=env,stdout=output,stderr=output)
            graceful_shutdown=False
            window=wait_for(find_window)
            raise_window(display,window)
            focus(display,window,1,0)
            flush(display)
            translate(display,window,root,0,0,c.byref(offset_x),c.byref(offset_y),c.byref(child))
            assert get_geometry(display,window,c.byref(geometry_root),c.byref(geometry_x),c.byref(geometry_y),
                                c.byref(window_width),c.byref(window_height),c.byref(border_width),c.byref(window_depth))
            scale_x=window_width.value/window_base_width
            scale_y=scale_x
            logical_height=window_height.value/scale_x
            wait_for(lambda: text().count("[wi::initializer] BitForge Engine Initialized") >= 2 or editor.poll() is not None)
            assert text().count("[wi::initializer] BitForge Engine Initialized") >= 2, \
                "restarted editor did not finish engine initialization"
            time.sleep(1.2)
            move_pointer(1400,500)
            capture("main-dock-restored.png")
            restored_divider=pixel_rgb(work/"main-dock-restored.png",760,400)
            assert 55 <= restored_divider[0] <= 90 and 70 <= restored_divider[1] <= 105, \
                "custom dock splitter position was not restored after restart"
            close_window(window)
            editor.wait(15)
            assert editor.returncode == 0, "restored docking editor process did not shut down cleanly"
            graceful_shutdown=True
        elif args.mode == "main-shell-center-docking":
            source = (1340,65) # Components tab in the right-side stack.
            target = (620,320) # Center of the viewport stack.
            preview_samples=((360,150),(620,150),(880,150),(360,320),(880,320),(360,500),(620,500),(880,500))
            move_pointer(1500,500)
            capture("main-center-dock-baseline.png")
            baseline_colors=[pixel_rgb(work/"main-center-dock-baseline.png",*point) for point in preview_samples]
            baseline_blue_bias=sum(blue-red for red,green,blue in baseline_colors)/len(baseline_colors)

            motion(display,-1,offset_x.value+round(source[0]*scale_x),offset_y.value+round(source[1]*scale_y),0)
            button(display,1,1,0)
            flush(display)
            time.sleep(.15)
            motion(display,-1,offset_x.value+round(target[0]*scale_x),offset_y.value+round(target[1]*scale_y),0)
            flush(display)
            time.sleep(.25)
            capture("main-center-dock-preview.png")
            preview_colors=[pixel_rgb(work/"main-center-dock-preview.png",*point) for point in preview_samples]
            preview_blue_bias=sum(blue-red for red,green,blue in preview_colors)/len(preview_colors)
            assert preview_blue_bias-baseline_blue_bias > 20, \
                "dragging Components to the viewport center did not show a center-dock preview"
            keyboard("Escape")
            button(display,1,0,0)
            flush(display)
            time.sleep(.2)
            move_pointer(1500,500)
            capture("main-center-dock-cancelled.png")
            cancelled_colors=[pixel_rgb(work/"main-center-dock-cancelled.png",*point) for point in preview_samples]
            cancelled_blue_bias=sum(blue-red for red,green,blue in cancelled_colors)/len(cancelled_colors)
            assert preview_blue_bias-cancelled_blue_bias > 20, \
                "Escape did not clear the center-dock preview"

            drag(source,target)
            time.sleep(.3)
            move_pointer(1500,500)
            capture("main-center-dock-components.png")
            click(80,65) # Activate Scene Viewport from the merged stack.
            time.sleep(.2)
            capture("main-center-dock-viewport.png")
            comparison = subprocess.run(
                ["compare", "-metric", "AE", "-crop", "1200x500+0+80",
                 str(work/"main-center-dock-components.png"), str(work/"main-center-dock-viewport.png"), "null:"],
                text=True, capture_output=True)
            assert float(comparison.stderr.strip().split()[0]) > 4000, \
                "the Scene Viewport tab did not activate after center docking Components"
            click(230,65) # Return to Components and verify the second tab remains interactive.
            time.sleep(.2)
            capture("main-center-dock-components-reactivated.png")
            comparison = subprocess.run(
                ["compare", "-metric", "AE", "-crop", "1200x500+0+80",
                 str(work/"main-center-dock-components-reactivated.png"), str(work/"main-center-dock-viewport.png"), "null:"],
                text=True, capture_output=True)
            assert float(comparison.stderr.strip().split()[0]) > 4000, \
                "the Components tab did not reactivate after switching to Scene Viewport"
            keyboard("Tab",control=True)
            time.sleep(.2)
            capture("main-center-dock-keyboard-viewport.png")
            comparison = subprocess.run(
                ["compare", "-metric", "AE", "-crop", "1200x500+0+80",
                 str(work/"main-center-dock-components-reactivated.png"), str(work/"main-center-dock-keyboard-viewport.png"), "null:"],
                text=True, capture_output=True)
            assert float(comparison.stderr.strip().split()[0]) > 4000, \
                "Ctrl+Tab did not switch the active viewport/Components stack"
            keyboard("Tab",control=True,shift=True)
            time.sleep(.2)
            capture("main-center-dock-keyboard-components.png")
            comparison = subprocess.run(
                ["compare", "-metric", "AE", "-crop", "1200x500+0+80",
                 str(work/"main-center-dock-components-reactivated.png"), str(work/"main-center-dock-keyboard-components.png"), "null:"],
                text=True, capture_output=True)
            assert float(comparison.stderr.strip().split()[0]) < 4000, \
                "Ctrl+Shift+Tab did not return to Components in the active stack"

            close_window(window)
            editor.wait(15)
            assert editor.returncode == 0, "center-docking editor process did not shut down cleanly"
            graceful_shutdown=True
            window=None
            saved_layout=(work/"config.ini").read_text()
            assert re.search(r"(?m)^main_dock_customized\s*=\s*true$",saved_layout), \
                "center dock state was not saved before restart"
            dock_data=decode_main_dock_config(saved_layout)
            assert has_center_docked_viewport_and_components(dock_data), \
                "Components and Scene Viewport were not persisted in the same tab stack"

            editor=subprocess.Popen(command,cwd=work,env=env,stdout=output,stderr=output)
            graceful_shutdown=False
            window=wait_for(find_window)
            raise_window(display,window)
            focus(display,window,1,0)
            flush(display)
            translate(display,window,root,0,0,c.byref(offset_x),c.byref(offset_y),c.byref(child))
            assert get_geometry(display,window,c.byref(geometry_root),c.byref(geometry_x),c.byref(geometry_y),
                                c.byref(window_width),c.byref(window_height),c.byref(border_width),c.byref(window_depth))
            scale_x=window_width.value/window_base_width
            scale_y=scale_x
            logical_height=window_height.value/scale_x
            wait_for(lambda: text().count("[wi::initializer] BitForge Engine Initialized") >= 2 or editor.poll() is not None)
            assert text().count("[wi::initializer] BitForge Engine Initialized") >= 2, \
                "restarted editor did not finish engine initialization"
            time.sleep(1.2)
            move_pointer(1500,500)
            capture("main-center-dock-restored.png")
            click(80,65)
            time.sleep(.2)
            capture("main-center-dock-restored-viewport.png")
            comparison = subprocess.run(
                ["compare", "-metric", "AE", "-crop", "1200x500+0+80",
                 str(work/"main-center-dock-restored.png"), str(work/"main-center-dock-restored-viewport.png"), "null:"],
                text=True, capture_output=True)
            assert float(comparison.stderr.strip().split()[0]) > 4000, \
                "the restored center-docked tab stack did not activate Scene Viewport"
            close_window(window)
            editor.wait(15)
            assert editor.returncode == 0, "restored center-docking editor did not shut down cleanly"
            graceful_shutdown=True
        elif args.mode=="layout-persistence":
            tab_y=round(logical_height-66)
            drag((1055,tab_y),(1150,80))
            see("Tab moved")
            settings=work/"xdg"/"Bitmark Systems"/"BitForge Editor"/"workspaces"/"graph.bfdock"
            wait_for(lambda: settings.is_file())
            saved=settings.read_text()
            assert "BITFORGE_GRAPH_WORKSPACE 1" in saved and "BFDOCK 1" in saved and "\nV " in saved, \
                "nested dock layout and split ratio were not saved"
            capture("layout-split.png")

            click(880,25)
            for _ in range(3): keyboard("Down")
            keyboard("Return")
            see("scene panel closed")
            click(880,25)
            for _ in range(4): keyboard("Down")
            keyboard("Return")
            see("scene panel opened")
            drag((1247,tab_y),(1150,80)) # Redock Scene above the other tabs before restarting.
            wait_for(lambda: settings.read_text().count("\nV ") >= 1)
            saved=settings.read_text()
            assert "\nV " in saved, "reopened panel could not be redocked"

            close_window(window)
            editor.wait(15)
            assert editor.returncode == 0, "first editor process did not shut down cleanly"
            graceful_shutdown=True
            window=None
            editor=subprocess.Popen(command,cwd=work,env=env,stdout=output,stderr=output)
            graceful_shutdown=False
            window=wait_for(find_window)
            raise_window(display,window)
            focus(display,window,1,0)
            flush(display)
            translate(display,window,root,0,0,c.byref(offset_x),c.byref(offset_y),c.byref(child))
            assert get_geometry(display,window,c.byref(geometry_root),c.byref(geometry_x),c.byref(geometry_y),
                                c.byref(window_width),c.byref(window_height),c.byref(border_width),c.byref(window_depth))
            scale_x=window_width.value/window_base_width
            scale_y=scale_x
            logical_height=window_height.value/scale_x
            sidebar_height_scale=max(0.0,min(1.0,(logical_height-36-50-38)/648))
            see("Workspace layout restored")
            assert settings.read_text() == saved, "restored editor changed the persisted dock layout"
            capture("layout-restored.png")

            click(880,25)
            for _ in range(2): keyboard("Down")
            keyboard("Return")
            see("Workspace layout reset to default")
            default_settings=settings.read_text()
            assert "T 5" in default_settings and "\nV " not in default_settings and "\nH " not in default_settings, \
                "Reset layout did not persist the default workspace"
        elif args.mode=="native-authoring":
            see("Opened Graph.bf")
            click(1100,320) # Choose the i32 AddCampaignPoints overload.
            keyboard("Down")
            keyboard("Return")
            click(1100,251) # Select the Native operation in the node palette.
            for _ in range(11):
                keyboard("Down")
            keyboard("Return")
            click(1100,288) # Add the selected native call.
            drag((235,132),(731,174))
            see("Wire updated")
            drag((938,156),(529,132))
            wait_for(lambda: text().count("Wire updated") >= 2)
            click(510,26)
            see("Graph saved")
            saved = graph.read_text()
            assert 'meta "type" "5501781180575623304"' in saved
            assert 'meta "member" "16064852137867053304"' in saved
            assert 'data-in "arg0" "i32" "0"' in saved
            assert 'meta "result" "918273645005"' in saved
            click(585,26)
            see("Bytecode active · building native patch")
            see("Native patch active")
            cli = args.editor.parent.parent / "Scripting" / "bitforge"
            subprocess.run([str(cli), "test", str(entry), "918273645001", "918273645002", "0"], check=True)
            click(1100,320) # Choose the inherited ActorComponent.health property.
            for _ in range(9):
                keyboard("Down")
            keyboard("Return")
            click(1100,251)
            for _ in range(12):
                keyboard("Down")
            keyboard("Return")
            click(1100,288) # Add property_get.
            click(510,26)
            see("Graph saved")
            saved = graph.read_text()
            property_get = re.search(r'  node \d+ "property_get"\n(.*?)  endnode', saved, re.S)
            assert property_get and 'meta "member" "11911054959452119741"' in property_get[1]
            assert 'meta "type" "5501781180575623304"' in property_get[1]
            assert 'meta "result" "918273645005"' in property_get[1]
            click(1100,251)
            for _ in range(13):
                keyboard("Down")
            keyboard("Return")
            click(1100,288) # Add property_set with a typed value pin.
            click(510,26)
            wait_for(lambda: text().count("Graph saved") >= 3)
            saved = graph.read_text()
            property_set = re.search(r'  node \d+ "property_set"\n(.*?)  endnode', saved, re.S)
            assert property_set and 'meta "member" "11911054959452119741"' in property_set[1]
            assert 'meta "type" "5501781180575623304"' in property_set[1]
            assert 'data-in "arg0" "i32" "0"' in property_set[1]
            capture("native-overload-authoring.png")
        elif args.mode=="dev":
            click(585,26)
            see("Compile succeeded · play requires Linux Debug")
            click(270,173)
            click(1060,370)
            keyboard("a",True)
            keyboard("7")
            click(1060,405)
            see("Default updated")
            click(1090,448)
            click(510,26)
            wait_for(lambda: '"i32" "42"' in graph.read_text())
            click(1210,448)
            click(510,26)
            wait_for(lambda: text().count("Graph saved") >= 2)
            assert '"i32" "7"' in graph.read_text()
            click(346, 26)
            wait_for(lambda: text().count("Opened Graph.bf") == 2)
            click(585, 26)
            capture("edited.png")
            click(785, 26)
        elif args.mode=="cache":
            click(585,26)
            see("Native patch active")
            assert "cached object" not in text()
            click(270,173)
            click(1060,370)
            keyboard("a",True)
            keyboard("7")
            click(1060,405)
            see("Default updated")
            click(585,26)
            wait_for(lambda: text().count("Native patch active") == 2)
            assert "cached object" not in text()
            click(1090,448) # Undo to the original body
            click(585,26)
            see("Native patch active · cached object")
            capture("cached-patch.png")
        elif args.mode=="diff":
            click(270,173)
            click(1060,370)
            keyboard("a",True)
            keyboard("7")
            click(1060,405)
            see("Default updated")
            keyboard("d",control=True,shift=True)
            see("Graph changes · 1")
            click(1082,67)
            see("modified pin #106 · default · 42 → 7")
            capture("graph-diff.png")
            keyboard("z",True)
            keyboard("d",control=True,shift=True)
            keyboard("d",control=True,shift=True)
            see("Graph changes · 0")
            keyboard("y",True)
            keyboard("s",True)
            see("Graph saved")
            keyboard("d",control=True,shift=True)
            keyboard("d",control=True,shift=True)
            wait_for(lambda: text().count("Graph changes · 0") == 2)
            assert '"i32" "7"' in graph.read_text()
        elif args.mode=="merge":
            click(270,173)
            click(1060,370)
            keyboard("a",True)
            keyboard("7")
            click(1060,405)
            see("Default updated")
            keyboard("m",control=True,shift=True)
            see("Enter the common base")
            type_text("base.bf")
            click(726,67)
            type_text("incoming.bf")
            click(1090,67)
            see("Merge conflicts · 1")
            click(610,111)
            see("pin #106 · default · base 42 | ours 7 | incoming 9")
            capture("merge-conflict.png")
            keyboard("z",True)
            see("Working graph changed · preview the merge again.")
            keyboard("y",True)
            click(1090,67)
            wait_for(lambda: text().count("Merge conflicts · 1") == 2)
            click(770,111)
            wait_for(lambda: text().count("Merge conflicts · 1") == 3)
            click(915,111)
            wait_for(lambda: text().count("Merge conflicts · 1") == 4)
            click(430,111)
            keyboard("Down")
            keyboard("Return")
            click(610,111)
            see("node #102 · position · base 10240, 20480 | ours 20480, 20480 | incoming 30720, 20480")
            capture("merge-position-conflict.png")
            click(915,111)
            see("Merge ready")
            click(1200,111)
            see("Merge applied · save to write the working asset")
            assert '"42"' in graph.read_text() and layout.read_text() == ours_layout
            keyboard("z",True)
            keyboard("s",True)
            see("Graph saved")
            assert '"7"' in graph.read_text() and '"Incoming graph"' not in graph.read_text()
            assert layout.read_text() == ours_layout
            keyboard("y",True)
            keyboard("s",True)
            wait_for(lambda: text().count("Graph saved") == 2)
            assert '"9"' in graph.read_text() and '"Incoming graph"' in graph.read_text()
            assert (work / "incoming.bf").read_text() == incoming_text
            assert layout.read_text() == incoming_layout
            assert (work / "incoming.bflayout").read_text() == incoming_layout
        elif args.mode=="merge-wires":
            keyboard("m",control=True,shift=True)
            see("Enter the common base")
            type_text("base.bf")
            click(726,67)
            type_text("incoming.bf")
            click(1090,67)
            see("Merge conflicts · 1")
            click(610,111)
            see("edge #103 · connection · base 103 → 105 | ours 103 → 111 | incoming 103 → 113")
            capture("wiring-conflict.png")
            click(915,111)
            see("Merge ready")
            click(1200,111)
            see("Merge applied · save to write the working asset")
            assert graph.read_text() == ours_wiring
            keyboard("s",True)
            see("Graph saved")
            assert "edge 103 113" in graph.read_text() and "edge 103 111" not in graph.read_text()
            keyboard("z",True)
            keyboard("s",True)
            wait_for(lambda: text().count("Graph saved") == 2)
            assert graph.read_text() == ours_wiring and (work / "incoming.bf").read_text() == incoming_wiring
        elif args.mode=="merge-dangling":
            keyboard("m",control=True,shift=True)
            see("Enter the common base")
            type_text("base.bf")
            click(726,67)
            type_text("incoming.bf")
            click(1090,67)
            see("Merge conflicts · 1")
            click(610,111)
            see("edge 103 → 111 · connection · connection has missing or incompatible endpoints")
            click(915,111)
            see("Select a conflict that offers a choice of sides.")
            click(1055,111)
            see("Merge ready")
            click(1055,111)
            wait_for(lambda: text().count("Merge conflicts · 1") == 2)
            click(1055,111)
            wait_for(lambda: text().count("Merge ready") == 2)
            click(1200,111)
            see("Merge applied · save to write the working asset")
            assert graph.read_text() == ours_wiring
            keyboard("s",True)
            see("Graph saved")
            assert "edge 103" not in graph.read_text()
            assert (work / "incoming.bf").read_text() == incoming_wiring
        elif args.mode=="rename":
            keyboard("F2")
            see("Rename graphs · select other graphs")
            keyboard("a",True)
            type_text("Sum constants")
            click(1100,201)
            keyboard("Down")
            keyboard("Down")
            keyboard("Return")
            click(470,67)
            keyboard("a",True)
            keyboard("BackSpace")
            keyboard("Return")
            see("graph #540 needs a nonblank name")
            type_text("Double value")
            capture("batch-rename.png")
            keyboard("Return")
            see("Graphs renamed · 2")
            assert graph.read_text() == fixture.read_text()
            keyboard("z",True)
            keyboard("s",True)
            see("Graph saved")
            restored = graph.read_text()
            assert 'graph 501 function "Add constants"' in restored
            assert 'graph 540 function "Scale by two"' in restored
            keyboard("y",True)
            keyboard("s",True)
            wait_for(lambda: text().count("Graph saved") == 2)
            saved = graph.read_text()
            assert 'graph 501 function "Sum constants"' in saved
            assert 'graph 540 function "Double value"' in saved
            assert 'meta "graph" "540"' in saved
        elif args.mode=="batch-defaults":
            def stage(value):
                click(1060,402)
                keyboard("a",True)
                type_text(value)
                click(1060,439)

            keyboard("e",control=True,shift=True)
            see("Batch defaults · stage each value")
            click(270,215)
            stage("7")
            see("Staged defaults · 1")
            click(1100,201)
            click(1100,257)
            click(270,215)
            stage("9")
            see("Staged defaults · 2")
            click(744,67)
            see("Staged pin #106")
            capture("staged-defaults.png")
            assert graph.read_text() == batch_source
            click(890,67)
            wait_for(lambda: text().count("Staged defaults · 1") == 2)
            stage("7")
            wait_for(lambda: text().count("Staged defaults · 2") == 2)
            click(1040,67)
            see("Defaults updated · 2")
            assert graph.read_text() == batch_source
            keyboard("z",True)
            keyboard("s",True)
            see("Graph saved")
            assert graph.read_text() == batch_source
            keyboard("y",True)
            keyboard("s",True)
            wait_for(lambda: text().count("Graph saved") == 2)
            edited = graph.read_text()
            assert 'pin 106 data-in "value" "i32" "7"' in edited
            assert 'pin 206 data-in "value" "i32" "9"' in edited
        elif args.mode in ("function-authoring", "try-call-authoring"):
            recoverable = args.mode == "try-call-authoring"
            click(1130,225)
            see("Add a parameter with")
            click(136,69)
            keyboard("a",True)
            type_text("seed:u32=22")
            click(369,69)
            see("Parameter added")
            click(610,69)
            keyboard("Down")
            keyboard("Return")
            click(970 if recoverable else 860,69)
            see("Try call added" if recoverable else "Call added")
            click(1218,69)
            capture("authored-call.png")
            if recoverable:
                click(510,26)
                see("Graph saved")
                saved = graph.read_text()
                assert '"try_call"' in saved
                assert 'exec-out "success"' in saved and 'exec-out "failure"' in saved
                assert 'meta "asset" "1300"\n    meta "graph" "1301"' in saved
                capture("authored-try-call.png")
            else:
                for number, (start, finish) in enumerate((
                    ((245,152),(269,152)), ((245,152),(508,150)), ((714,150),(269,152)),
                    ((245,172),(508,170)), ((938,150),(269,172)),
                ), 1):
                    drag(start,finish)
                    wait_for(lambda: text().count("Wire updated") >= number)
                click(510,26)
                see("Graph saved")
                saved = graph.read_text()
                assert 'data-out "seed" "u32" ""\n      meta "default" "22"' in saved
                assert 'meta "asset" "1300"\n    meta "graph" "1301"' in saved
                assert 'data-in "arg2" "u32" ""' in saved
                click(585,26)
                see("Native patch active")
                cli = args.editor.parent.parent / "Scripting" / "bitforge"
                subprocess.run([str(cli),"test",str(entry),"100","101","34","22"],check=True)
                capture("wired-call.png")
        elif args.mode == "widening":
            click(1130,225)
            see("Add a parameter with")
            for index, parameter in enumerate(("seed:i32", "wide:u64"), 1):
                click(136,69)
                keyboard("a",True)
                type_text(parameter)
                click(369,69)
                wait_for(lambda: text().count("Parameter added") >= index)
            click(1218,69)
            drag((245,192),(269,172))
            see("Pins have incompatible types")
            drag((245,172),(269,172))
            see("Wire updated")
            click(510,26)
            see("Graph saved")
            click(585,26)
            see("Native patch active")
            cli = args.editor.parent.parent / "Scripting" / "bitforge"
            subprocess.run([str(cli),"test",str(entry),"100","101","-2147483648",
                            "-2147483648","18446744073709551615"],check=True)
            capture("widening.png")
        elif args.mode == "bit-shift":
            click(1130,225)
            see("Add a parameter with")
            for index, parameter in enumerate(("bits:u64", "count:i32"), 1):
                click(136,69)
                keyboard("a",True)
                type_text(parameter)
                click(369,69)
                wait_for(lambda: text().count("Parameter added") >= index)
            click(1218,69)
            click_rail(1222,249)
            for _ in range(2):
                keyboard("Down")
            keyboard("Return")
            click_rail(1090,251)
            for _ in range(26):
                keyboard("Down")
            keyboard("Return")
            click_rail(1090,288)
            see("Choose an integer type for the bitwise node")
            click(1222,249)
            for _ in range(5):
                keyboard("Down")
            keyboard("Return")
            click(1090,288)
            capture("shift-node.png")
            for number, (start, finish) in enumerate((
                ((245,172),(508,158)), ((245,192),(508,178)), ((714,158),(269,172)),
            ), 1):
                drag(start,finish)
                wait_for(lambda: text().count("Wire updated") >= number)
            click(510,26)
            see("Graph saved")
            assert 'data-in "right" "i32" "1"' in graph.read_text()
            click(585,26)
            see("Native patch active")
            cli = args.editor.parent.parent / "Scripting" / "bitforge"
            subprocess.run([str(cli),"test",str(entry),"100","101","1",
                            "18446744073709551615","63"],check=True)
            capture("wired-shift.png")
        elif args.mode in ("remainder", "negate"):
            is_remainder = args.mode == "remainder"
            click(1130,225)
            see("Add a parameter with")
            parameters = ("value:i32", "divisor:i32") if is_remainder else ("value:i32",)
            for index, parameter in enumerate(parameters, 1):
                click(136,69)
                keyboard("a",True)
                type_text(parameter)
                click(369,69)
                wait_for(lambda: text().count("Parameter added") >= index)
            click(1218,69)
            click(1222,249)
            for _ in range(2 if is_remainder else 1):
                keyboard("Down")
            keyboard("Return")
            click(1090,251)
            for _ in range(35 if is_remainder else 36):
                keyboard("Down")
            keyboard("Return")
            click(1090,288)
            see("Choose an integer type for remainder" if is_remainder else
                "Choose a signed integer or floating-point type for negate")
            click(1222,249)
            for _ in range(6):
                keyboard("Up")
            keyboard("Return")
            click(1090,288)
            wires = [((245,172),(508,158)), ((714,158),(269,172))]
            if is_remainder:
                wires.insert(1, ((245,192),(508,178)))
            for number, (start, finish) in enumerate(wires, 1):
                drag(start,finish)
                wait_for(lambda: text().count("Wire updated") >= number)
            click(510,26)
            see("Graph saved")
            assert f'"{args.mode}"' in graph.read_text()
            click(585,26)
            see("Native patch active")
            cli = args.editor.parent.parent / "Scripting" / "bitforge"
            prefix = [str(cli), "test", str(entry), "100", "101"]
            result_args = ["-2", "-17", "3"] if is_remainder else ["17", "-17"]
            subprocess.run(prefix + result_args, check=True)
            fault_args = ["0", "17", "0"] if is_remainder else ["0", "-2147483648"]
            fault = subprocess.run(prefix + fault_args, text=True, capture_output=True)
            assert fault.returncode != 0 and "arithmetic fault" in fault.stderr, fault.stderr
            capture(f"wired-{args.mode}.png")
        elif args.mode == "string-ops":
            click(1130,225)
            see("Add a parameter with")
            for index, parameter in enumerate(("first:string", "second:string"), 1):
                click(136,69)
                keyboard("a",True)
                type_text(parameter)
                click(369,69)
                wait_for(lambda: text().count("Parameter added") >= index)
            click(1218,69)
            for index in (37, 38):
                click_rail(1090,251)
                for _ in range(index):
                    keyboard("Down")
                keyboard("Return")
                click_rail(1090,288)
            capture("string-operation-nodes.png")
            for number, (start, finish) in enumerate((
                ((245,172),(508,158)), ((245,192),(508,178)),
                ((714,158),(732,158)), ((938,158),(269,172)),
            ), 1):
                drag(start,finish)
                wait_for(lambda: text().count("Wire updated") >= number)
            click(510,26)
            see("Graph saved")
            saved = graph.read_text()
            assert '"string_concat"' in saved and '"string_byte_length"' in saved
            click(585,26)
            see("Native patch active")
            cli = args.editor.parent.parent / "Scripting" / "bitforge"
            for expected, first, second in (("8", "Café", " λ"), ("0", "", "")):
                subprocess.run([str(cli),"test",str(entry),"100","101",expected,first,second],check=True)
            capture("wired-string-operations.png")
        elif args.mode in ("boolean", "string", "enum-values"):
            click(1130,225)
            see("Add a parameter with")
            operand_type = {"boolean": "bool", "string": "string", "enum-values": "enum:4890"}[args.mode]
            for index, parameter in enumerate((f"first:{operand_type}", f"second:{operand_type}"), 1):
                click(136,69)
                keyboard("a",True)
                type_text(parameter)
                click(369,69)
                wait_for(lambda: text().count("Parameter added") >= index)
            click(1218,69)
            click(1222,249)
            for _ in range({"bool": 6, "string": 7, "enum:4890": 8}[operand_type]):
                keyboard("Down")
            keyboard("Return")
            click(1090,251)
            for _ in range(9):
                keyboard("Down")
            keyboard("Return")
            click(1090,288)
            for number, (start, finish) in enumerate((
                ((245,172),(508,158)), ((245,192),(508,178)), ((714,158),(269,172)),
            ), 1):
                drag(start,finish)
                wait_for(lambda: text().count("Wire updated") >= number)
            click(510,26)
            see("Graph saved")
            saved = graph.read_text()
            default = {"bool": "true", "string": "", "enum:4890": "123"}[operand_type]
            assert '"equal"' in saved and f'data-in "right" "{operand_type}" "{default}"' in saved
            click(585,26)
            see("Native patch active")
            cli = args.editor.parent.parent / "Scripting" / "bitforge"
            left, different = {"bool": ("false", "true"), "string": ("Café", "café"), "enum:4890": ("123", "456")}[operand_type]
            for expected, right in (("false", different), ("true", left)):
                subprocess.run([str(cli),"test",str(entry),"100","101",expected,left,right],check=True)
            capture(f"wired-{args.mode}.png")
        elif args.mode in ("macro-authoring", "macro-specialization"):
            click(1210,230)
            see("Macro created")
            click(1130,225)
            see("Select a macro boundary")
            for count, (x, spec) in enumerate(((100, "value:$T.numeric=57"), (490, "total:$T")), 1):
                click(x,161)
                click(136,69)
                keyboard("a", True)
                type_text(spec)
                click(369,69)
                wait_for(lambda: text().count("Macro port added") >= count)
            click(1218,69)
            drag((246,152),(394,152))
            see("Wire updated")
            click(1100,165)
            keyboard("Return")
            click(1130,225)
            see("Add a parameter with")
            click(610,69)
            keyboard("Down")
            keyboard("Return")
            click(925,69)
            see("Call added")
            click(1218,69)
            drag((714,150),(269,172))
            wait_for(lambda: text().count("Wire updated") >= 2)
            cli = args.editor.parent.parent / "Scripting" / "bitforge"
            if args.mode == "macro-specialization":
                click(1130,225)
                see("Add a parameter with")
                click(508,233)
                click(500,110)
                keyboard("a", True)
                type_text("i32")
                click(1100,110)
                see("Macro pin type set")
                click(510,26)
                see("Graph saved")
                saved = graph.read_text()
                assert 'macro "Macro 2"' in saved and saved.count('meta "macro_port"') == 2
                assert 'meta "constraint.T" "numeric"' in saved and 'data-in "value" "i32" ""' in saved
                click(585,26)
                see("Native patch active")
                subprocess.run([str(cli),"test",str(entry),"100","101","57"],check=True)
                capture("macro-specialization.png")
            else:
                click(510,26)
                see("Graph saved")
                saved = graph.read_text()
                assert 'macro "Macro 2"' in saved and saved.count('meta "macro_port"') == 2
                assert 'meta "constraint.T" "numeric"' in saved and 'data-in "value" "?" ""' in saved
                click(585,26)
                see("Native patch active")
                subprocess.run([str(cli),"test",str(entry),"100","101","57"],check=True)
                click(1100,165)
                keyboard("Down")
                keyboard("Return")
                click(1130,225)
                click(125,161)
                click(136,69)
                keyboard("a",True)
                type_text("extra:i32=0")
                click(369,69)
                wait_for(lambda: text().count("Macro port added") >= 3)
                click(1100,207)
                keyboard("Up")
                keyboard("Return")
                click(680,160)
                click(1080,69)
                see("Macro call refreshed")
                click(510,26)
                see("Graph saved")
                assert graph.read_text().count('meta "macro_port"') == 3
                click(585,26)
                see("Native patch active")
                subprocess.run([str(cli),"test",str(entry),"100","101","57"],check=True)
                capture("macro-authoring.png")
        elif args.mode == "struct-pins":
            click(1100,76)
            keyboard("Down")
            keyboard("Return")
            click(1100,111)
            see("Opened Struct values")
            click(270,172)
            click(1100,405)
            see("Struct pin expanded")
            click(270,192)
            click(1100,405)
            wait_for(lambda: text().count("Struct pin expanded") == 2)
            drag((246,212),(270,212))
            see("Wire updated")
            click(270,172)
            click(1100,405)
            see("disconnect expanded fields before collapsing the pin")
            click(510,26)
            see("Graph saved")
            saved = graph.read_text()
            count = re.search(r'pin (\d+) data-in "Count" "i32" "0"', saved)
            assert count and f"edge 5575 {count.group(1)}" in saved
            assert 'meta "struct_parent" "5580"' in saved
            click(585,26)
            see("Native patch active")
            capture("struct-pins.png")
        elif args.mode == "nested-values":
            click(1100,76)
            keyboard("Down")
            keyboard("Return")
            click(1100,111)
            see("Opened Struct values")
            click(585,26)
            see("Native patch active")
            cli = args.editor.parent.parent / "Scripting" / "bitforge"
            subprocess.run([str(cli),"test",str(entry),"5200","5534","17"],check=True)
            capture("nested-values.png")
        elif args.mode == "struct-values":
            for index in (39, 40, 41):
                click(1090,251)
                for _ in range(index):
                    keyboard("Down")
                keyboard("Return")
                click(1090,288)
            capture("struct-nodes.png")
            for number, (start, finish) in enumerate((
                ((245,172),(508,158)), ((714,158),(60,298)), ((266,298),(732,158)), ((938,158),(269,172)),
            ), 1):
                drag(start,finish)
                wait_for(lambda: text().count("Wire updated") >= number)
            click(60,318)
            click(1100,369)
            keyboard("a", control=True)
            type_text("57")
            click(1100,405)
            see("Default updated")
            click(510,26)
            see("Graph saved")
            saved = graph.read_text()
            assert '"make_struct"' in saved and '"struct_get"\n    meta "field" "2"' in saved
            assert '"struct_with"\n    meta "field" "2"' in saved and 'data-in "replacement" "i32" "57"' in saved
            click(585,26)
            see("Native patch active")
            cli = args.editor.parent.parent / "Scripting" / "bitforge"
            subprocess.run([str(cli),"test",str(entry),"100","101","57","42"],check=True)
            capture("wired-struct.png")
        elif args.mode == "recover-conversion":
            click(334,125)
            click(1222,249)
            for _ in range(4):
                keyboard("Down")
            keyboard("Return")
            click(1090,251)
            for _ in range(20):
                keyboard("Down")
            keyboard("Return")
            click(1090,288)
            capture("added-recovery.png")
            for number, (start, finish) in enumerate((
                ((245,152),(732,158)), ((245,172),(732,178)),
                ((938,158),(489,152)), ((938,178),(489,152)),
            ), 1):
                drag(start,finish)
                wait_for(lambda: text().count("Wire updated") >= number)
            click(510,26)
            see("Graph saved")
            assert '"try_convert"\n    meta "result" "3345"' in graph.read_text()
            click(585,26)
            see("Native patch active")
            cli = args.editor.parent.parent / "Scripting" / "bitforge"
            subprocess.run([str(cli),"test",str(entry),"3300","3341","18446744073709551615","-1"],check=True)
            subprocess.run([str(cli),"test",str(entry),"3300","3341","42","42"],check=True)
            capture("wired-recovery.png")
        elif args.mode=="parameter-default":
            click(236,173)
            click(1100,369)
            keyboard("a",True)
            keyboard("9")
            click(1100,405)
            see("Default updated")
            click(510,26)
            see("Graph saved")
            assert 'pin 1305 data-out "second" "u32" ""\n      meta "default" "9"' in graph.read_text()
            click(585,26)
            see("Native patch active")
            capture("parameter-default.png")
        elif args.mode in ("unsigned", "double", "wide-integer", "string-field", "enum-field", "struct-field", "nested-field"):
            if args.mode == "unsigned":
                tab_y = logical_height - 36 - 17
                drag((1055,tab_y),(1267,tab_y))
                see("Tab moved")
                click(1247,tab_y)
                see("Scene panel selected")
                click(1055,tab_y)
                see("Project panel selected")
                drag((1247,tab_y),(1037,tab_y))
                wait_for(lambda: text().count("Tab moved") >= 2)
                click(1055,tab_y)
                wait_for(lambda: text().count("Scene panel selected") >= 2)
                motion(display,-1,offset_x.value+round(1055*scale_x),offset_y.value+round(tab_y*scale_y),0)
                button(display,1,1,0)
                flush(display)
                time.sleep(.2)
                motion(display,-1,offset_x.value+round(1267*scale_x),offset_y.value+round(tab_y*scale_y),0)
                flush(display)
                time.sleep(.2)
                keyboard("Escape")
                button(display,1,0,0)
                flush(display)
                time.sleep(.3)
                see("Tab move cancelled")
                drag((1055,tab_y),(900,450)) # Dropping outside the tab strip keeps the order.
                click(1055,tab_y)
                wait_for(lambda: text().count("Scene panel selected") >= 3)
                assert text().count("Tab moved") == 2
                drag((1055,tab_y),(1150,80)) # Split Scene above the other tabs.
                wait_for(lambda: text().count("Tab moved") >= 3)
                available = logical_height - 36 - 50 - 4
                upper_tab_y = 50 + min(available / 2, available - 426) - 17
                selected_before = text().count("Scene panel selected")
                click(1100,upper_tab_y)
                wait_for(lambda: text().count("Scene panel selected") > selected_before)
                divider_y = upper_tab_y + 19
                drag((1150,divider_y),(1150,divider_y-35))
                see("Dock divider resized")
                drag((1150,divider_y-35),(1150,divider_y))
                wait_for(lambda: text().count("Dock divider resized") >= 2)
                keyboard("3", alt=True) # The Graph stack remains independently active.
                drag((1100,upper_tab_y),(1037,tab_y)) # Merge back into the lower stack.
                wait_for(lambda: text().count("Tab moved") >= 4)
                selected_before = text().count("Scene panel selected")
                click(1055,tab_y)
                wait_for(lambda: text().count("Scene panel selected") > selected_before)
                keyboard("3", alt=True)
                drag((1026,450),(910,450))
                see("Panel resized")
                drag((910,450),(1026,450))
                wait_for(lambda: text().count("Panel resized") >= 2)
                motion(display,-1,offset_x.value+round(1026*scale_x),offset_y.value+round(450*scale_y),0)
                button(display,1,1,0)
                flush(display)
                time.sleep(.2)
                motion(display,-1,offset_x.value+round(910*scale_x),offset_y.value+round(450*scale_y),0)
                flush(display)
                time.sleep(.2)
                keyboard("Escape")
                button(display,1,0,0)
                flush(display)
                time.sleep(.3)
                see("Panel resize cancelled")
                drag((1026,450),(910,450)) # Cancellation restored the original divider position.
                wait_for(lambda: text().count("Panel resized") >= 3)
                drag((910,450),(1026,450))
                wait_for(lambda: text().count("Panel resized") >= 4)
            if args.mode in ("enum-field", "struct-field", "nested-field"):
                keyboard("2", alt=True) # Select Project before opening a project asset.
                see("Project panel selected")
                click(1100,76)
                for _ in range(1 if args.mode == "enum-field" else 2):
                    keyboard("Down")
                keyboard("Return")
                click(1100,111)
                see({
                    "enum-field": "Opened Persistent enum state",
                    "struct-field": "Opened Persistent item",
                    "nested-field": "Opened Persistent inventory slot",
                }[args.mode])
            keyboard("4", alt=True) # Select the Details panel for class variables.
            see("Details panel selected")
            scalar_type, value, type_steps = {
                "unsigned": ("u32", "4294967295", 1),
                "double": ("f64", "1.0000000000000002", 3),
                "wide-integer": ("u64", "18446744073709551615", 5),
                "string-field": ("string", "ready for play", 7),
                "enum-field": ("enum:4890", "123", 8),
                "struct-field": ("struct:5290", "", 10),
                "nested-field": ("struct:5292", "", 11),
            }[args.mode]
            click_rail(1110,611)
            keyboard("Up")
            keyboard("Return")
            keyboard("3", alt=True) # Select Graph before using its palette.
            see("Graph panel selected")
            click(1222,249)
            for _ in range(type_steps):
                keyboard("Down")
            keyboard("Return")
            click(1090,251)
            for _ in range(3):
                keyboard("Down")
            keyboard("Return")
            click(1090,288)
            if args.mode == "unsigned":
                click(1090,251)
                for _ in range(19):
                    keyboard("Down")
                keyboard("Return")
                click(1090,288)
            keyboard("4", alt=True) # Return to Details to author the class field.
            see("Details panel selected")
            click_rail(1145,646)
            keyboard("a",True)
            type_text(f"total:{scalar_type}={value}")
            click_rail(1145,682)
            see("Class variable added")
            click(510,26)
            see("Graph saved")
            assert f'variable "total" "{scalar_type}" "{value}"' in graph.read_text()
            assert graph.read_text().count(f'data-in "initial" "{scalar_type}"') == 2
            if args.mode == "unsigned":
                assert re.search(r'node \d+ "convert"\s+pin \d+ data-in "input" "u32" "0"\s+endpin\s+'
                                 r'pin \d+ data-out "value" "f32" ""', graph.read_text())
            click(585,26)
            see("Native patch active")
            capture(f"{args.mode}-graph.png")
            if args.mode in ("struct-field", "nested-field"):
                keyboard("5", alt=True) # Select the Play panel for actor attachment.
                click_rail(1100,538)
                see("Event assigned to scene actor")
                keyboard("1", alt=True) # Select the scene hierarchy.
                see("Scene panel selected")
                capture("scene-hierarchy.png")
                click_rail(1100,65) # Filter with a query that has no scene matches.
                keyboard("a",True)
                type_text("No matching entity")
                time.sleep(.35)
                capture("scene-hierarchy-empty.png")
                comparison = subprocess.run(
                    ["compare", "-metric", "AE", str(work / "scene-hierarchy.png"),
                     str(work / "scene-hierarchy-empty.png"), "null:"],
                    text=True, capture_output=True)
                assert float(comparison.stderr.strip().split()[0]) > 1000, \
                    "scene hierarchy search did not hide non-matching entities"
                click_rail(1100,135) # Empty result list must not select a hidden entity.
                assert "Scene entity selected" not in text()
                click_rail(1100,65)
                keyboard("a",True)
                type_text("Persistent item")
                time.sleep(.35)
                click_rail(1100,135) # Select the matching row in the native TreeList.
                capture("scene-hierarchy-selected.png")
                see("Scene entity selected")
                keyboard("5", alt=True)
                click(657,26)
                see("Playing isolated scene")
                capture("struct-field-play.png")
                click(724,26)
                see("Play stopped")
                click(785,26)
                time.sleep(1)
                keyboard("f", alt=True) # Open the main editor's native File menu after closing the graph.
                for _ in range(3):
                    keyboard("Down")
                keyboard("Return") # File > Save
                wait_for(lambda: scene_path.is_file() and scene_path.stat().st_size > 0)
                keyboard("s", control=True)
                see("Scene saved: " + str(scene_path)) # Verify the editor's Ctrl+S quicksave after File > Save.
        elif args.mode == "struct-reload":
            keyboard("2", alt=True) # Select Project before opening the struct asset.
            see("Project panel selected")
            click(1100,76)
            keyboard("Down")
            keyboard("Down")
            keyboard("Return")
            click(1100,111)
            see("Opened Persistent item")
            keyboard("5", alt=True) # Select Play before attaching the script actor.
            see("Play panel selected")
            click(1100,538)
            see("Event assigned to scene actor")
            click(1110,500)
            click(1100,556)
            click(1100,538)
            wait_for(lambda: text().count("Event assigned to scene actor") >= 2)
            click(585,26)
            see("Native patch active")
            click(657,26)
            see("Playing isolated scene")

            structs_path.write_text(structs_path.read_text().replace('  meta "2" "Count:i32"',
                '  meta "2" "Count:i32"\n  meta "9" "Active:bool"'))
            click(585,26)
            see("Building native patch · waiting to publish schema")
            wait_for(lambda: text().count("Native patch active") >= 2)
            time.sleep(1)
            assert "Play stopped" not in text() and "Compile error" not in text()
            capture("struct-reloaded.png")
            click(724,26)
            see("Play stopped")
            click(785,26)
            time.sleep(1)
            keyboard("f", alt=True) # Open the main editor's native File menu after closing the graph.
            for _ in range(3):
                keyboard("Down")
            keyboard("Return") # File > Save
            wait_for(lambda: scene_path.is_file() and scene_path.stat().st_size > 0)
            keyboard("s", control=True)
            see("Scene saved: " + str(scene_path)) # Verify the editor's Ctrl+S quicksave after File > Save.
        elif args.mode=="members":
            keyboard("4", alt=True) # Select the Details panel.
            see("Details panel selected")
            click_rail(1110,611) # open the class-variable selector
            keyboard("Up") # choose New variable above the existing field
            keyboard("Return")
            click_rail(1145,682)
            see("Class variable added")
            click_rail(1145,646)
            keyboard("a",True)
            type_text("bonus:f32=2.75")
            click_rail(1145,682)
            see("Class variable updated")
            click_rail(1145,646)
            keyboard("a",True)
            type_text("native:bitforge.gameplay.ActorComponent")
            click_rail(1145,682)
            see("Native base updated")
            click(510,26)
            see("Graph saved")
            wait_for(lambda: ' variable "bonus" "f32" "2.75"' in graph.read_text())
            assert re.search(r'meta "native_base" "[1-9][0-9]*"', graph.read_text())
            click(585,26)
            see("Native patch active")
            capture("class-native-base.png")
        elif args.mode=="conditions":
            click(405,128)
            keyboard("F9",True)
            see("Condition: arg0:i32=3")
            type_text("local0:f32=nan")
            keyboard("Return")
            see("Invalid condition")
            keyboard("a",True)
            type_text("local0:f32=99")
            keyboard("Return")
            see("Conditional breakpoint set")
            capture("conditional-breakpoint.png")
            keyboard("F9",True)
            keyboard("a",True)
            keyboard("BackSpace")
            keyboard("Return")
            see("Unconditional breakpoint set")
            capture("unconditional-breakpoint.png")
            keyboard("F9")
            see("Breakpoint removed · 301/304")
        elif args.mode=="watches":
            keyboard("F9",control=True,shift=True)
            see("Watches · enter")
            click(448,67)
            see("Pause a scripted actor to inspect it.")
            click(170,67)
            type_text("arg")
            keyboard("Return")
            see("Invalid watch")
            keyboard("a",True)
            type_text("local0")
            keyboard("Return")
            see("Watch added · local0")
            type_text("0.local00")
            keyboard("Return")
            see("Watch already exists · local0")
            keyboard("a",True)
            type_text("1.arg0")
            keyboard("Return")
            see("Watch added · 1.arg0")
            capture("watch-list.png")
            click(1103,67)
            see("Watch removed · 1.arg0")
            keyboard("Escape")
            keyboard("F9",control=True,shift=True)
            wait_for(lambda: text().count("Watches · enter") == 2)
            click(1103,67)
            see("Watch removed · local0")
            click(170,67)
            type_text("self.field.350")
            keyboard("Return")
            see("Watch added · self.field.350")
        elif args.mode=="search":
            def search(query):
                keyboard("f",True)
                keyboard("a",True)
                type_text(query)
                keyboard("Return")

            search("Scale")
            see("Search results · 2")
            click(1210,67)
            see("Opened search result · Scale by two")
            click(486,67) # Graph refs
            see("Search results · 1")
            click(1210,67)
            see("Opened search result · call")
            capture("graph-reference.png")

            search("boost_amount")
            wait_for(lambda: text().count("Search results · 1") == 2)
            click(1210,67)
            see("Opened search result · boost_amount")
            click(631,67) # Member refs
            see("Search results · 4")
            capture("member-references.png")
            click(1135,26) # Close the search row
            click(1145,646)
            keyboard("a",True)
            type_text("searchbonus:f32=1.5")
            click(1145,682)
            see("Class variable updated")

            search("searchbonus")
            wait_for(lambda: text().count("Search results · 1") == 3)
            click(1210,67)
            see("Opened search result · searchbonus")
            search("Scale")
            wait_for(lambda: text().count("Search results · 2") == 2)
            click(1210,67)
            see("Save your graph or undo your edits before switching files.")
            keyboard("z",True)
            click(1210,67)
            wait_for(lambda: text().count("Opened search result · Scale by two") == 2)
            assert "searchbonus" not in (work / "Boost.bf").read_text()
        elif args.mode=="modes":
            click(585,26)
            see("Bytecode active · building native patch")
            see("Native patch active")

            click(1020,26)
            keyboard("Down") # Interpreted only
            keyboard("Return")
            see("Debug mode changed · compile before playing")
            click(655,26)
            see("Compile the current graph before starting play")
            assert text().count("Native patch active") == 1
            click(585,26)
            see("Bytecode active · interpreted only")
            click(655,26)
            see("Place a script actor in this scene before playing")
            assert text().count("Native patch active") == 1

            click(1020,26)
            click(1020,111) # Native only
            wait_for(lambda: text().count("Debug mode changed") == 2)
            click(585,26)
            see("Building native patch · native only")
            wait_for(lambda: text().count("Native patch active") == 2)
            assert text().count("Bytecode active") == 2
            capture("native-mode.png")
            click(1218,26)
            see("Script profiling armed for play")
            click(1218,26)
            see("Profile stopped · see engine backlog")
            see("Profile summary · 0 graph/backend rows")
            see("Node profile · 0 node/backend rows")
        elif args.mode=="debug":
            keyboard("5", alt=True) # Select Play before attaching the script actor.
            see("Play panel selected")
            click(1100,538)
            see("Event assigned to scene actor")
            click(580,26)
            see("Native patch active")
            click(657,26)
            see("Playing isolated scene")
            capture("playing.png")
            # Disconnect the final member_set -> return edge in Boost.bf.
            drag((486,312),(599,153))
            see("Wire updated")
            click(582,26)
            see("Compile error")
            click(514,26)
            see("Graph saved")
            assert "edge 306 308" not in graph.read_text()
            capture("failure.png")
            click(785,26)
        elif args.mode=="hybrid":
            keyboard("5", alt=True) # Select Play before attaching the script actor.
            see("Play panel selected")
            click(1100,538) # place start
            see("Event assigned")
            click(1110,500) # lifecycle dropdown
            click(1100,556) # choose Update
            capture("update-role.png")
            click(1100,538) # place update
            wait_for(lambda: text().count("Event assigned") >= 2)
            click(585,26)
            see("Native patch active")
            click(656,26)
            see("Playing isolated scene")
            capture("before.png")
            click(314,173)
            click(1070,368)
            keyboard("a",True)
            for char in "false":
                keyboard(char)
            click(1100,405)
            see("Default updated")
            click(585,26)
            wait_for(lambda: text().count("Bytecode active") >= 2)
            wait_for(lambda: text().count("Native patch active") >= 2)
            assert "Compile error" not in text() and "Play stopped" not in text()
            capture("after.png")
            time.sleep(1)
            capture("after_later.png")
            click(508,26)
            see("Graph saved")
            assert '"bool" "false"' in graph.read_text()
            click(724,26)
            see("Play stopped")
        elif args.mode=="browser":
            click(785,26)
            time.sleep(.75)
            capture("editor-main.png")
            click(990,18)
            time.sleep(.5)
            capture("content-browser.png")
            click(280,197) # Select the open project's graph registry.
            time.sleep(.25)
            capture("project-graphs.png")
            click(510,200)
            time.sleep(.5)
            capture("graph-from-content-browser.png")
            comparison = subprocess.run(
                ["compare", "-metric", "AE", str(work / "project-graphs.png"),
                 str(work / "graph-from-content-browser.png"), "null:"],
                text=True, capture_output=True)
            changed_pixels = float(comparison.stderr.strip().split()[0])
            assert changed_pixels > 1000, "opening a project graph did not switch away from the Content Browser"
            click(785,26) # Close the graph workspace back to the main editor.
            time.sleep(.5)
            click(990,18) # Reopen the Content Browser.
            time.sleep(.5)
            click(280,225) # Select the distinct project content roots view.
            time.sleep(.25)
            capture("project-content.png")
            click(510,200) # Select the configured source root.
            time.sleep(.2)
            click(510,200) # Open the selected source root.
            time.sleep(.25)
            capture("source-root-files.png")
            click(700,108)
            keyboard("a", control=True)
            type_text("Graph.bf")
            keyboard("Return")
            time.sleep(.25)
            capture("source-root-graph.png")
            click(510,200) # Open a graph found under the source root.
            time.sleep(.5)
            capture("graph-from-source-root.png")
            comparison = subprocess.run(
                ["compare", "-metric", "AE", str(work / "source-root-graph.png"),
                 str(work / "graph-from-source-root.png"), "null:"],
                text=True, capture_output=True)
            changed_pixels = float(comparison.stderr.strip().split()[0])
            assert changed_pixels > 1000, "opening a source-root graph did not switch away from the Content Browser"
            click(785,26)
            time.sleep(.5)
            click(990,18)
            time.sleep(.5)
            click(280,225) # Return to the project's configured roots.
            time.sleep(.25)
            click(700,108)
            keyboard("a", control=True)
            keyboard("BackSpace")
            keyboard("Return")
            time.sleep(.2)
            click(300,665) # Show all roots from the selected source root.
            time.sleep(.25)
            click(765,200) # Select ProjectContent for content asset operations.
            time.sleep(.5)
            click(450,674) # Enter a new project folder name.
            type_text("CreatedDuringSmoke")
            capture("project-content-folder-name.png")
            click(540,674) # Create the folder in the active content root.
            time.sleep(.25)
            capture("project-content-created-folder.png")
            assert (work / "ProjectContent" / "CreatedDuringSmoke").is_dir(), \
                "content browser did not create the requested project folder"
            click(765,674) # Arm stable-ID-preserving project file rename.
            click(510,360) # Select Answer.bf as the rename target.
            capture("project-content-rename-target.png")
            click(650,674)
            keyboard("a", control=True)
            type_text("RenamedAnswer.bf")
            capture("project-content-rename-name.png")
            click(765,674)
            time.sleep(.5)
            assert not (work / "ProjectContent" / "Answer.bf").exists() and \
                (work / "ProjectContent" / "RenamedAnswer.bf").is_file(), \
                "content browser did not rename the indexed project graph"
            assert "asset 100" in (work / "ProjectContent" / "RenamedAnswer.bf").read_text(), \
                "renaming a project graph changed its stable asset ID"
            click(700,108)
            keyboard("a", control=True)
            type_text("Referenced.jpg")
            keyboard("Return")
            time.sleep(.25)
            click(765,674) # Arm rename for the stable-ID referenced content asset.
            click(510,200) # Select the filtered Referenced.jpg item.
            click(650,674)
            keyboard("a", control=True)
            type_text("RenamedReferenced.jpg")
            click(765,674)
            time.sleep(.5)
            assert not (work / "ProjectContent" / "Referenced.jpg").exists() and \
                (work / "ProjectContent" / "RenamedReferenced.jpg").is_file(), \
                "content browser did not rename the referenced project asset"
            assert 'asset 777001 "ProjectContent/RenamedReferenced.jpg"' in entry.read_text(), \
                "renaming a referenced asset changed or lost its stable project ID"
            click(700,108)
            keyboard("a", control=True)
            type_text("RenamedReferenced.jpg")
            keyboard("Return")
            time.sleep(.25)
            click(850,674) # Arm duplication for the referenced content asset.
            click(510,200) # Select the filtered image asset.
            click(850,674)
            time.sleep(.5)
            duplicates = list((work / "ProjectContent").glob("RenamedReferenced Copy*.jpg"))
            assert len(duplicates) == 1 and \
                (work / "ProjectContent" / "RenamedReferenced.jpg").is_file(), \
                "content browser did not duplicate the referenced asset"
            project_records = entry.read_text()
            duplicate_reference = next((line for line in project_records.splitlines()
                if line.endswith('"ProjectContent/' + duplicates[0].name + '"')), "")
            duplicate_id = int(re.match(r"asset (\d+)", duplicate_reference).group(1)) if duplicate_reference else 0
            assert 'asset 777001 "ProjectContent/RenamedReferenced.jpg"' in project_records and \
                duplicate_id > 900001, \
                "duplicating a referenced asset did not assign a new stable project ID"
            click(700,108)
            keyboard("a", control=True)
            type_text("RenamedReferenced Copy.jpg")
            keyboard("Return")
            time.sleep(.25)
            click(850,644) # Arm deletion of the filtered duplicate asset.
            click(510,200) # Select the duplicate.
            click(850,644) # Confirm deletion of the selected project asset.
            time.sleep(.5)
            assert not duplicates[0].exists() and \
                'asset ' + str(duplicate_id) + ' "ProjectContent/' + duplicates[0].name + '"' not in entry.read_text() and \
                (work / "ProjectContent" / "RenamedReferenced.jpg").is_file(), \
                "content browser did not remove only the selected referenced asset"
            click(700,108)
            keyboard("a", control=True)
            keyboard("BackSpace")
            keyboard("Return")
            (work / "ProjectContent" / "NewWhileOpen.txt").write_text("refresh smoke")
            time.sleep(1.25)
            capture("project-content-refreshed.png")
            comparison = subprocess.run(
                ["compare", "-metric", "AE", str(work / "project-content.png"),
                 str(work / "project-content-refreshed.png"), "null:"],
                text=True, capture_output=True)
            changed_pixels = float(comparison.stderr.strip().split()[0])
            assert changed_pixels > 1000, "new project content did not refresh while browsing"
            (work / "ProjectContent" / "Reveal & Folder").mkdir()
            time.sleep(1.0)
            click(700,108)
            keyboard("a", control=True)
            keyboard("BackSpace")
            type_text("Reveal")
            keyboard("Return")
            time.sleep(.25)
            click(850,604) # Arm reveal for a project-owned folder.
            click(510,200) # Select the filtered folder.
            wait_for(lambda: (work / "revealed-path.txt").exists())
            assert (work / "revealed-path.txt").read_text().strip() == str(work / "ProjectContent" / "Reveal & Folder"), \
                "reveal did not pass the project folder as a single path argument"
            click(700,108)
            keyboard("a", control=True)
            keyboard("BackSpace")
            keyboard("Return")
            time.sleep(.25)
            click(510,200) # Enter the nested project content folder.
            time.sleep(.25)
            capture("project-content-nested.png")
            comparison = subprocess.run(
                ["compare", "-metric", "AE", str(work / "project-content.png"),
                 str(work / "project-content-nested.png"), "null:"],
                text=True, capture_output=True)
            changed_pixels = float(comparison.stderr.strip().split()[0])
            assert changed_pixels > 1000, "entering a project content folder did not change the view"
            click(300,660) # Return to the project content root.
            time.sleep(.25)
            capture("project-content-root-restored.png")
            click(700,108) # Filter the project content by path.
            keyboard("a", control=True)
            type_text("no-such-project-asset")
            keyboard("Return")
            time.sleep(.25)
            capture("project-content-filtered.png")
            comparison = subprocess.run(
                ["compare", "-metric", "AE", str(work / "project-content.png"),
                 str(work / "project-content-filtered.png"), "null:"],
                text=True, capture_output=True)
            changed_pixels = float(comparison.stderr.strip().split()[0])
            assert changed_pixels > 1000, "content search did not change the project view"
            click(700,108)
            keyboard("a", control=True)
            type_text("Answer")
            keyboard("Return")
            time.sleep(.25)
            click(510,200) # Open the project-owned graph from its content root.
            time.sleep(.5)
            capture("graph-from-project-content.png")
            wait_for(lambda: text().count("[BitForge Scripting] Opened Numbers") >= 2)
        if "AddressSanitizer" in text() or "runtime error:" in text() or "editor just crashed" in text():
            raise RuntimeError("editor reported a fault, inspect " + str(log))
    finally:
        if editor.poll() is None:
            if window is not None:
                try:
                    close_window(window)
                    editor.wait(10)
                    graceful_shutdown=True
                except subprocess.TimeoutExpired:
                    editor.terminate()
                    try:
                        editor.wait(3)
                    except subprocess.TimeoutExpired:
                        editor.kill()
                        editor.wait(3)
            else:
                editor.terminate()
                try:
                    editor.wait(3)
                except subprocess.TimeoutExpired:
                    editor.kill()
                    editor.wait(3)
        shutdown_log = log.read_text(errors="replace").lower()
        for marker in ("addresssanitizer", "runtime error:", "editor just crashed",
                       "corrupted size", "double free or corruption", "malloc():"):
            if marker in shutdown_log:
                raise RuntimeError("editor reported a memory fault, inspect " + str(log))
        if window is not None and not graceful_shutdown:
            raise RuntimeError("editor did not exit after a graceful window close, inspect " + str(log))
        if editor.returncode != 0:
            raise RuntimeError("editor exited with status " + str(editor.returncode) + ", inspect " + str(log))
        if args.mode in ("main-shell-compact", "main-shell-browser-restore"):
            saved_layout = (work / "config.ini").read_text()
            match = re.search(r"(?m)^content_browser\.height\s*=\s*([0-9.]+)$", saved_layout)
            assert match, "Content Browser height was not stored in the per-user editor layout"
            if args.mode == "main-shell-compact":
                assert 275 <= float(match.group(1)) <= 304, \
                    "resized Content Browser height was not saved to the per-user editor layout"
                assert re.search(r"(?m)^components\.visible\s*=\s*false$", saved_layout), \
                    "closing both Scene Outliner and Details did not persist its legacy combined visibility state"
                assert re.search(r"(?m)^outliner\.visible\s*=\s*false$", saved_layout) and \
                    re.search(r"(?m)^details\.visible\s*=\s*false$", saved_layout), \
                    "compact layout did not persist independent Scene Outliner and Details visibility"
                assert re.search(r"(?m)^content_browser\.visible\s*=\s*true$", saved_layout), \
                    "opening Content Browser did not persist its visibility state"
        if args.mode == "main-shell-panel-restore":
            saved_layout = (work / "config.ini").read_text()
            assert re.search(r"(?m)^components\.visible\s*=\s*false$", saved_layout), \
                "restored legacy combined inspector visibility was not retained"
            assert re.search(r"(?m)^outliner\.visible\s*=\s*false$", saved_layout) and \
                re.search(r"(?m)^details\.visible\s*=\s*true$", saved_layout), \
                "independent Scene Outliner and Details visibility was not restored"
            assert re.search(r"(?m)^content_browser\.visible\s*=\s*true$", saved_layout), \
                "restored Content Browser visibility was not retained"
        if args.mode == "main-shell-layout-reset":
            saved_layout = (work / "config.ini").read_text()
            assert re.search(r"(?m)^components\.visible\s*=\s*true$", saved_layout), \
                "Reset Main Layout did not restore the legacy combined inspector visibility"
            assert re.search(r"(?m)^outliner\.visible\s*=\s*true$", saved_layout) and \
                re.search(r"(?m)^details\.visible\s*=\s*true$", saved_layout), \
                "Reset Main Layout did not restore Scene Outliner and Details independently"
            assert re.search(r"(?m)^content_browser\.visible\s*=\s*false$", saved_layout), \
                "Reset Main Layout did not hide Content Browser"
            width = re.search(r"(?m)^components\.width\s*=\s*([0-9.]+)$", saved_layout)
            outliner = re.search(r"(?m)^components\.height\s*=\s*([0-9.]+)$", saved_layout)
            entities = re.search(r"(?m)^entities\.height\s*=\s*([0-9.]+)$", saved_layout)
            browser = re.search(r"(?m)^content_browser\.height\s*=\s*([0-9.]+)$", saved_layout)
            assert width and 330 <= float(width.group(1)) <= 345, \
                "Reset Main Layout did not restore the default inspector width"
            assert outliner and 275 <= float(outliner.group(1)) <= 285, \
                "Reset Main Layout did not restore the default Scene Outliner panel height"
            assert entities and 250 <= float(entities.group(1)) <= 265, \
                "Reset Main Layout did not restore the default entity-list height below its filter controls"
            assert browser and 250 <= float(browser.group(1)) <= 255, \
                "Reset Main Layout did not restore the responsive Content Browser default height"
        if args.mode == "main-shell-layout-migration":
            saved_layout = (work / "config.ini").read_text()
            dock_data = decode_main_dock_config(saved_layout)
            for panel_id in ("scene.viewport", "scene.components", "scene.details", "content.browser", "output.log"):
                assert panel_id in dock_data, \
                    "legacy dock migration omitted " + panel_id
            assert re.search(r"(?m)^outliner\.visible\s*=\s*true$", saved_layout) and \
                re.search(r"(?m)^details\.visible\s*=\s*true$", saved_layout), \
                "legacy Components visibility did not migrate to both Scene Outliner and Details"
            assert re.search(r"(?m)^main_dock_customized\s*=\s*true$", saved_layout), \
                "legacy dock migration did not persist the migrated layout"
        if args.mode == "main-shell-layout-recovery":
            saved_layout = (work / "config.ini").read_text()
            dock_data = decode_main_dock_config(saved_layout)
            assert dock_data.startswith("BFDOCK 1\n"), \
                "malformed main dock data was not replaced by a valid serialized layout"
            for panel_id in ("scene.viewport", "scene.components", "scene.details", "content.browser", "output.log"):
                assert panel_id in dock_data, \
                    "recovered main dock layout omitted " + panel_id
            assert re.search(r"(?m)^components\.visible\s*=\s*true$", saved_layout), \
                "main dock recovery did not retain Outliner and Details visibility"
            assert re.search(r"(?m)^content_browser\.visible\s*=\s*true$", saved_layout), \
                "main dock recovery did not retain Content Browser visibility"
        if args.mode == "main-shell-docking":
            saved_layout = (work / "config.ini").read_text()
            assert re.search(r"(?m)^main_dock_customized\s*=\s*true$", saved_layout), \
                "custom main dock state was not persisted"
            dock_data = decode_main_dock_config(saved_layout)
            assert dock_data.startswith("BFDOCK 1\n"), \
                "custom main dock tree was not serialized"
            split_fractions = [float(value) for value in re.findall(r"(?m)^H ([0-9.]+)$", dock_data)]
            assert len(split_fractions) >= 2, \
                "the custom dock tree did not preserve its nested edge split"
            assert 0.56 <= split_fractions[1] <= 0.66, \
                "the committed splitter resize was not persisted"
        if args.mode == "main-shell-center-docking":
            saved_layout = (work / "config.ini").read_text()
            dock_data = decode_main_dock_config(saved_layout)
            assert re.search(r"(?m)^main_dock_customized\s*=\s*true$", saved_layout), \
                "center-docked main layout was not persisted"
            assert has_center_docked_viewport_and_components(dock_data), \
                "center-docked panels did not restore as tabs in one stack"
        if args.mode == "main-shell-output-log":
            saved_layout = (work / "config.ini").read_text()
            assert re.search(r"(?m)^output_log\.visible\s*=\s*false$", saved_layout), \
                "closing Output Log did not persist its visibility"
            assert re.search(r"(?m)^content_browser\.visible\s*=\s*true$", saved_layout), \
                "closing Output Log did not return the shared bottom stack to Content Browser"
            dock_data = decode_main_dock_config(saved_layout)
            vertical_fractions = [float(value) for value in re.findall(r"(?m)^V ([0-9.]+)$", dock_data)]
            assert any(0.55 <= value <= 0.66 for value in vertical_fractions), \
                "resizing the bottom dock split did not persist its new fraction"
            order = re.search(r"(?m)^main_dock_bottom_order\s*=\s*(.+)$", saved_layout)
            assert order and order.group(1) == "output.log,content.browser", \
                "reordered bottom tabs were not saved in the per-user editor layout"

print("editor workflow", args.mode, "smoke passed", flush=True)
