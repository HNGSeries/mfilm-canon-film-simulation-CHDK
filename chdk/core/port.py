#!/usr/bin/env python3
"""The changes the M-Film core needs in CHDK's port of one PowerShot, on top of chdk.patch.

    python port.py <a tree of CHDK with chdk.patch> <camera> <firmware>

chdk.patch has what all cameras share, and the G7 X Mark II's own. The ports of the others were written
by different people over ten years, but what has to change in them is the same few things. So these are
rules, not patches: each says what it looks for, and stops the build when it is not there.
"""
import re
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from cameras import CAMERAS                                    # noqa: E402

tree, cam, fw = Path(sys.argv[1]), sys.argv[2], sys.argv[3]
C = CAMERAS[cam]
SUB = f"platform/{cam}/sub/{fw}"
MARK = "M-Film core"                    # in every file that is changed: not twice


def read(path):
    return (tree / path).read_bytes().decode("latin-1").replace("\r\n", "\n")


def write(path, s):
    (tree / path).write_bytes(s.encode("latin-1"))


def edit(path, *rules):
    """rules: (what it is, regular expression, replacement, how often: a number, or '+' for once or more)"""
    s = read(path)
    if MARK in s:
        return
    for what, find, put, times in rules:
        s, n = re.subn(find, put, s, flags=re.M)
        if n == 0 or (times != "+" and n != times):
            sys.exit(f"FAIL: {path}: {what}: found {n} times, wanted {times}")
    write(path, s + f"\n// {MARK}: changed by chdk/core/port.py\n" if path.endswith(".c") else s)


# Canon's CaptSeq, DvlpSeq, ExpDrv, FileWrite and MovieRecord tasks run as Canon made them. CHDK's hook on
# new tasks starts copies in their places, for features M-Film does not have: it is told Canon's own instead.
OWN = {"capt_seq_task": "task_CaptSeq", "dvlp_seq_task": "task_DvlpSeqTask", "exp_drv_task": "task_ExpDrv",
       "filewritetask": "task_FileWrite", "movie_record_task": "task_MovieRecord"}
boot = read(f"{SUB}/boot.c")
used = [own for copy, own in OWN.items() if re.search(rf"\b{copy}\b", boot)]
rules = [("CHDK's copies of Canon's tasks", r"\b(" + "|".join(OWN) + r")\b", lambda m: OWN[m.group(1)], "+"),
         ("SpyTask's stack", r'(_CreateTask\s*\("SpyTask",\s*0x19,\s*)0x2000', r"\g<1>0x6000", 1),
         ("the end of what it includes", r'\A((?:.*\n)*?(?:#include.*\n)+)',
          r"\1" + "".join(f"extern void {t}();\n" for t in used), 1)]
if C.get("exmem", {}).get("core_inside") and "CHDK_NOT_IN_CANON_HEAP" not in boot:
    # Canon's heap starts where Canon has it, as CHDK is not in front of it
    start = re.search(r"^MEMISOSTART\s*=\s*(0x\w+)", read(f"{SUB}/makefile.inc"), re.M).group(1)
    rules.append(("where Canon's heap starts", r'^"\s*LDR\s+R0, =new_sa.*\n"\s*LDR\s+R0, \[R0\].*\n', f'"    LDR     R0, ={start}\\\\n"\n', 1))
edit(f"{SUB}/boot.c", *rules)
write(f"{SUB}/Makefile", re.sub(r"[ \t]*\b(capt_seq|movie_rec|filewrite)\.[oc]\b", "", read(f"{SUB}/Makefile")))

# The keys that Canon does not see while M-Film has them (cameras.py)
if "keys" in C:
    was, to = C["keys"]
    edit(f"platform/{cam}/platform_kbd.h",
         ("KEYS_MASK2", rf"^(#define\s+KEYS_MASK2\s+)\(?0x{was:08X}\)?.*$", rf"\g<1>(0x{to:08X})        // {MARK}", 1))

# More memory than CHDK takes on this camera (cameras.py)
if "exmem" in C:
    size, skip = C["exmem"]["size"], C["exmem"]["skip"]
    for path in (f"platform/{cam}/makefile.inc", f"{SUB}/makefile.inc"):
        s = read(path)
        if MARK in s:
            continue
        s = re.sub(r"^(override )?(OPT_EXMEM_\w+|OPT_CHDK_IN_EXMEM|EXMEM_\w+)\s*=.*\n", "", s, flags=re.M)
        if path.startswith(SUB):
            if C["exmem"].get("core_inside"):
                s = re.sub(r"^(override )?OPT_CHDK_IN_ARAM\s*=.*\n", "", s, flags=re.M)
                s = re.sub(r"^ifdef OPT_CHDK_IN_ARAM\n[^\0]*^endif\n", "", s, flags=re.M)
                s = re.sub(r"^MEMISOSTART\s*=.*\n", "", s, flags=re.M)
            s = s.rstrip("\n") + f"\n\n# {MARK}\noverride OPT_EXMEM_MALLOC=1\nEXMEM_BUFFER_SIZE={size:#x}\nEXMEM_HEAP_SKIP={skip:#x}\n"
            if C["exmem"].get("core_inside"):
                # the camera gives memory from the end down, with 32 bytes of its own on either side
                s += f"override OPT_CHDK_IN_EXMEM=1\nMEMISOSTART={C['ram'] - skip - size - 32:#x}\n"
        write(path, s)

# Where Canon is told to load its palette, where CHDK's port does not say (cameras.py, mf_screen8.inc)
if "palette_control" in C:
    stubs = read(f"{SUB}/stubs_min.S")
    if not re.search(r"^DEF\(palette_control\b", stubs, re.M):
        if not re.search(rf"^DEF\(active_palette_buffer,\s*0x{C['palette_control']:X}\+0x8\)", stubs, re.M | re.I):
            sys.exit(f"FAIL: {SUB}/stubs_min.S: active_palette_buffer is not palette_control + 8")
        write(f"{SUB}/stubs_min.S", stubs.rstrip("\n") + f"\n\nDEF(palette_control, 0x{C['palette_control']:X})   // {MARK}: a guess, 8 before active_palette_buffer\n")

# The sharp screen (mf_screen.c): a layer of 720 x 480 of M-Film's own instead of CHDK's of half that
if C["screen"] == "rgba" and cam != "g7x2":
    edit(f"platform/{cam}/lib.c",
         ("the layer's variables", r"^int last_displaytype;\n",
          "int last_displaytype;\n\n"
          "unsigned int mf_canon_layer[sizeof(ximr_layer) / 4];\n"
          "volatile int mf_canon_layer_ok;\n"
          "volatile unsigned int mf_sharp_layer;   // a 720 x 480 RGBA buffer to show on the LCD instead of chdk_rgba, 0 = none\n"
          "int mf_on_lcd(void) { return bm_w == 360 && bm_h == 240; }\n", 1),
         ("Canon's layer, copied", r"^( *// Remove offset\n)",
          "            // one copy of Canon's layer record for MFILM.LOG\n"
          "            if (!mf_canon_layer_ok)\n"
          "            {\n"
          "                memcpy(mf_canon_layer, &ximr->layers[3], sizeof(mf_canon_layer));\n"
          "                mf_canon_layer_ok = 1;\n"
          "            }\n\n"
          r"\1", 1),
         ("the end of CHDK's layer", r"^(            ximr->layers\[3\]\.height = bm_h;\n)",
          r"\1" "\n"
          "            // the LCD's own resolution, not doubled\n"
          "            if (mf_sharp_layer && mf_on_lcd())\n"
          "            {\n"
          "                ximr->layers[3].scale = 0;\n"
          "                ximr->layers[3].src_w = ximr->layers[3].width = 720;\n"
          "                ximr->layers[3].src_h = ximr->layers[3].height = 480;\n"
          "                ximr->layers[3].bitmap = mf_sharp_layer;\n"
          "            }\n", 1))
