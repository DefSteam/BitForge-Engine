"""Exercise the real SDL3/Vulkan graph editor on an isolated X11 display."""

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
parser.add_argument("mode", choices=("dev", "debug", "hybrid", "browser", "members", "modes", "search", "cache", "conditions", "watches", "diff", "merge", "merge-wires", "merge-dangling", "rename", "batch-defaults", "unsigned", "double", "wide-integer", "parameter-default", "function-authoring", "try-call-authoring", "native-authoring", "widening", "recover-conversion", "bit-shift", "boolean", "remainder", "negate", "string", "string-ops", "string-field", "enum-values", "enum-field", "struct-values", "struct-field", "struct-reload", "nested-values", "nested-field", "struct-pins", "macro-authoring", "macro-specialization"))
args = parser.parse_args()
long_input_events = args.mode in ("batch-defaults", "diff", "unsigned", "double", "wide-integer", "parameter-default", "function-authoring", "try-call-authoring", "native-authoring", "widening", "recover-conversion", "bit-shift", "boolean", "remainder", "negate", "string", "string-ops", "string-field", "enum-values", "enum-field", "struct-values", "struct-field", "struct-reload", "nested-values", "nested-field", "struct-pins", "macro-authoring", "macro-specialization")
args.editor = args.editor.resolve()
args.repo = args.repo.resolve()
args.cache = args.cache.resolve()
if not args.editor.is_file() or not args.cache.is_dir():
    parser.error("expected a built editor and its warm shader cache")
if not shutil.which("import"):
    parser.error("ImageMagick import is required for screenshots")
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
shutil.copytree(args.cache,work/"shaders",symlinks=True,copy_function=shutil.copy2)
(work/"config.ini").write_text("width = 1280\nheight = 760\nwindow_maximized = false\n")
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
if args.mode in ("debug","hybrid","browser","members","modes","search","cache","conditions","watches","diff","merge","merge-wires", "merge-dangling","rename","batch-defaults","unsigned","double","wide-integer","parameter-default","function-authoring","try-call-authoring","native-authoring","widening","recover-conversion","bit-shift", "boolean", "remainder", "negate", "string", "string-ops", "string-field", "enum-values", "enum-field", "struct-values", "struct-field", "struct-reload","nested-values", "nested-field", "struct-pins", "macro-authoring", "macro-specialization"):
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
command=[str(args.editor),"vulkan","alwaysactive",str(entry)]
if os.environ.get("BITFORGE_EDITOR_GDB"):
    command=["gdb","--quiet","--batch","-ex","run","-ex","thread apply all bt","--args",*command]
window=None
graceful_shutdown=False
with log.open("w") as output:
    editor=subprocess.Popen(command,cwd=work,env=env,stdout=output,stderr=output)
    try:
        window=wait_for(find_window)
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
        scale_x=window_width.value/1280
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
        see("BitForge Engine Initialized")
        time.sleep(1)
        capture("graph.png")
        if args.mode=="native-authoring":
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
                click_rail(1100,75)
                see("Scene entity selected")
                keyboard("5", alt=True)
                click(657,26)
                see("Playing isolated scene")
                capture("struct-field-play.png")
                click(724,26)
                see("Play stopped")
                click(785,26)
                time.sleep(1)
                click(908,17)
                wait_for(lambda: scene_path.is_file() and scene_path.stat().st_size > 0)
        elif args.mode == "struct-reload":
            keyboard("2", alt=True) # Select Project before opening the struct asset.
            see("Project panel selected")
            click(1100,76)
            keyboard("Down")
            keyboard("Down")
            keyboard("Return")
            click(1100,111)
            see("Opened Persistent item")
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
            click(908,17)
            wait_for(lambda: scene_path.is_file() and scene_path.stat().st_size > 0)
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

print("graph workspace", args.mode, "smoke passed", flush=True)
