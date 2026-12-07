# M-Film CHDK (Darkrooms Compact — v0 Prototype)

ซอฟต์แวร์และต้นแบบฝั่งกล้อง **Canon PowerShot (CHDK)** สำหรับโปรเจกต์ M-Film แยก repository และโค้ดออกจาก Canon EOS / Magic Lantern และ Darkrooms Desktop อย่างชัดเจน

> **สถานะปัจจุบัน (เฟส 1 — บน PC เท่านั้น):**
> ยังเป็นโครงสร้างตั้งต้น เอกสารสถาปัตยกรรม สคริปต์ CHDK Lua และต้นแบบ C core ที่คอมไพล์และทดสอบบน PC แล้ว **ยังไม่ได้ทดสอบบนกล้อง PowerShot จริงแม้แต่ข้อเดียว** และยังไม่ได้สร้าง repository บน GitHub หรือออก release

## เป้าหมายฮาร์ดแวร์แรก (เปรียบเทียบ 2 รุ่น)
- **ตัวเลือกหลัก:** Canon PowerShot **G7 X** — DIGIC 6, 12-bit `.CR2`, ไม่มี `EXMEM`, มี `ARAM` 136 KB, บูตผ่าน SD bootable (`DISKBOOT.BIN`, FAT32)
- **ตัวเลือกคู่เทียบ:** Canon PowerShot **G5 X** — DIGIC 6, 14-bit `.CR2`, เปิด `EXMEM` 4 MB + `ARAM` 136 KB, บูตได้ทั้ง `PS.FI2` และ `DISKBOOT.BIN`

## ขอบเขตรุ่นทดสอบแรก (v0)
- เน้นความเสถียรเป็นหลัก **ไม่มีอนิเมชั่น** เมนูเปลี่ยนหน้าทันที ใช้ตัวเลขความคืบหน้า (`Step x of 4` + `%`) เฉพาะตอนล้างและบันทึกภาพ
- ล้างภาพบนกล้องได้เฉพาะขนาด **S (`720 × 480`)** — ขนาด **M** และ **L** แสดงป้าย `IN DEV` (กำลังพัฒนา) และล็อกกดเลือกไม่ได้
- บันทึกข้อมูลม้วน `ROLL_nnn.TXT` ลงโฟลเดอร์ `DCIM` ตามรูปแบบที่ Darkrooms บนคอมพิวเตอร์อ่านได้ตรงกันทุกเฟรม

## โครงสร้างโฟลเดอร์
```text
D:\Claude\mfilm-chdk\
├── docs/
│   └── architecture-s-prototype.md   # สถาปัตยกรรมไปป์ไลน์ล้าง S และงบประมาณ RAM (G7 X vs G5 X)
├── scripts/
│   └── mfilm_probe.lua               # สคริปต์ CHDK Lua ชุดแรก: วัดรุ่น/FW/RAM/ARAM/EXMEM + ทดสอบ ROLL_001.TXT
├── src/
│   ├── mfilm_config.h                # ค่าคงที่ฮาร์ดแวร์ งบ RAM สี 7 token และรหัสข้อผิดพลาด E-*
│   ├── mfilm_menu.h / .c             # State machine หน้าจอ v0 (S0–S11), ล็อก M/L (IN DEV), ล็อกปุ่มตอน Saving
│   ├── mfilm_dev_s.h / .c            # ต้นแบบไปป์ไลน์ล้าง S (720x480) แบบ band-streaming + baseline JPEG writer
│   └── mfilm_roll.h / .c             # ตัวเขียน ROLL_nnn.TXT แบบ low-level I/O ให้ตรงกับ Darkrooms rolls.py
├── tests/
│   ├── test_mfilm_core.c             # C test harness (คอมไพล์รันจริงบน PC: RAM/leak/5x develop/S6 lock/errors)
│   ├── test_pc_integration.py        # ตรวจ JPEG ที่ C core สร้าง + ตรวจ ROLL_001.TXT กับ Darkrooms rolls.py
│   └── run_pc_tests.py               # สคริปต์คอมไพล์ (MSVC/GCC/Clang) และรันชุดทดสอบบน PC ทั้งหมด
└── .gitignore
```

## วิธีรันชุดทดสอบบน PC
```powershell
python tests/run_pc_tests.py
```
ชุดทดสอบจะคอมไพล์ `src/*.c` + `tests/test_mfilm_core.c` ด้วย MSVC (`cl.exe`) หรือ GCC (หากมี), รัน unit tests และ 5x consecutive S develop พร้อมตรวจการรั่วของหน่วยความจำ (`0 bytes leaked`), แล้วรัน `tests/test_pc_integration.py` เพื่อยืนยันไฟล์ `.JPG` และความเข้ากันได้ของ `ROLL_001.TXT` กับ Darkrooms

## สิ่งที่ยังต้องรอทดสอบบนกล้องจริง
ดูรายละเอียดครบถ้วนใน [docs/architecture-s-prototype.md](docs/architecture-s-prototype.md) §6:
- บูต CHDK 1.7.0 และรัน `scripts/mfilm_probe.lua` วัด `Free Memory / ARAM / EXMEM` จริงในโหมด Playback และ Rec
- ยืนยันการเขียน `ROLL_001.TXT` และ `.TMP → .JPG` ใน `DCIM` ว่าไม่ค้างบน G7 X / G5 X
- ตรวจการแสดงผล 360×240 / 32 สี (XIMR), การจับปุ่ม (`ALT`, `MENU`, `SET`, วงแหวน), ตัวถอด CR2 Lossless JPEG บนกล้องจริง และเกณฑ์ล้าง S ติดต่อกัน 5 ภาพ + ปิดเปิดกล้องแล้วถ่ายต่อได้
