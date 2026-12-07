# M-Film CHDK (Darkrooms Compact — v0 Prototype)

ซอฟต์แวร์และต้นแบบฝั่งกล้อง **Canon PowerShot (CHDK)** สำหรับโปรเจกต์ M-Film แยก repository และโค้ดออกจาก Canon EOS / Magic Lantern และ Darkrooms Desktop อย่างชัดเจน

> **สถานะปัจจุบัน (เฟส 1 — บน PC เท่านั้น):**
> ยังเป็นโครงสร้างตั้งต้น เอกสารสถาปัตยกรรม สคริปต์ CHDK Lua และต้นแบบ C core ที่คอมไพล์และทดสอบบน PC แล้ว **ยังไม่ได้ทดสอบบนกล้อง PowerShot จริงแม้แต่ข้อเดียว** และยังไม่ได้สร้าง repository บน GitHub หรือออก release

## เป้าหมายฮาร์ดแวร์แรก (เปรียบเทียบ 2 รุ่น)
- **ตัวเลือกหลัก:** Canon PowerShot **G7 X** — DIGIC 6, 12-bit `.CR2` (unsliced, RGGB), ไม่มี `EXMEM`, มี `ARAM` 136 KB, บูตผ่าน SD bootable (`DISKBOOT.BIN`, FAT32)
- **ตัวเลือกคู่เทียบ:** Canon PowerShot **G5 X** — DIGIC 6, 14-bit `.CR2` (unsliced, RGGB), เปิด `EXMEM` 4 MB + `ARAM` 136 KB, บูตได้ทั้ง `PS.FI2` และ `DISKBOOT.BIN`

## ขอบเขตรุ่นทดสอบแรก (v0)
- เน้นความเสถียรเป็นหลัก **ไม่มีอนิเมชั่น** เมนูเปลี่ยนหน้าทันที ใช้ตัวเลขความคืบหน้า (`Step x of 4` + `%`) เฉพาะตอนล้างและบันทึกภาพ
- ล้างภาพบนกล้องได้เฉพาะขนาด **S (`720 × 480` ใน Mode B หรือ `540 × 360` ใน Mode C fallback)** — ขนาด **M** และ **L** แสดงป้าย `IN DEV` (กำลังพัฒนา) และล็อกกดเลือกไม่ได้
- บันทึกข้อมูลม้วน `ROLL_nnn.TXT` ลงโฟลเดอร์ `DCIM` ตามรูปแบบที่ Darkrooms บนคอมพิวเตอร์อ่านได้ตรงกันทุกเฟรม (ป้องกันการเขียนทับม้วนเดิมด้วย `O_CREAT | O_EXCL`)

## โครงสร้างโฟลเดอร์
```text
D:\Claude\mfilm-chdk\
├── docs/
│   └── architecture-s-prototype.md   # สถาปัตยกรรมไปป์ไลน์ล้าง S และงบประมาณ RAM สูตรเดียว (G7 X vs G5 X)
├── scripts/
│   └── mfilm_probe.lua               # สคริปต์ CHDK Lua ชุดแรก: วัดรุ่น/FW/RAM/ARAM/EXMEM + ทดสอบ ROLL_001.TXT
├── src/
│   ├── mfilm_config.h                # ค่าคงที่ฮาร์ดแวร์ งบ RAM (Mode B/C), CFA, สี 7 token และรหัส E-*
│   ├── mfilm_menu.h / .c             # State machine หน้าจอ v0 (S0–S11), ล็อก M/L (IN DEV), ยกเลิกกลับ S5, ล็อกปุ่ม S7b
│   ├── mfilm_dev_s.h / .c            # ต้นแบบล้าง S แบบ band-streaming + Baseline JPEG + atomic save 8.3 (.TMP/.OLD)
│   └── mfilm_roll.h / .c             # ตัวเขียน ROLL_nnn.TXT แบบ low-level I/O + O_EXCL กันเขียนทับ
├── tests/
│   ├── test_mfilm_core.c             # C test harness (RAM/5472px/leak/O_EXCL/atomic overwrite/cancel/CFA/slice/S6 lock)
│   ├── test_pc_integration.py        # ตรวจ JPEG + Darkrooms rolls.py + ตรวจ CHDK Lua (ห้าม math.floor)
│   └── run_pc_tests.py               # คอมไพล์ (WSL GCC + ASan/UBSan / GCC / Clang / MSVC), รันเทสต์ และล้าง build/tests/out
└── .gitignore
```

## วิธีรันชุดทดสอบบน PC
```powershell
python tests/run_pc_tests.py
```
- กำหนดพาธ Darkrooms เองได้ผ่านตัวแปรแวดล้อม `DARKROOMS_APP_DIR` (หากไม่ตั้ง สคริปต์จะค้นหาพาธมาตรฐานในเครื่อง และจะ **fail ทันที** หากไม่พบ `rolls.py` แทนการข้ามเงียบ)
- หลังรันเสร็จ สคริปต์จะลบโฟลเดอร์ชั่วคราว `build/` และ `tests/out/` อัตโนมัติ (ส่ง `--keep-artifacts` หากต้องการเก็บไฟล์ผลลัพธ์ไว้ตรวจดู)

## คำเตือนสำคัญสำหรับผู้ทดสอบเมื่อรัน `scripts/mfilm_probe.lua` บนกล้องจริง
- สคริปต์จะตรวจก่อนเสมอและ **ไม่เขียนทับ** หากมี `ROLL_001.TXT` อยู่บนการ์ดแล้ว
- หากเปิดพารามิเตอร์ `t=1` เพื่อทดสอบสร้าง `ROLL_001.TXT` สคริปต์จะสร้างม้วนจำลองที่มีเฟรม 1 (`f/2.8` จำลอง) — **กรุณาลบไฟล์ `ROLL_001.TXT` ทดสอบนี้ออกจากการ์ดหลังตรวจสอบเสร็จ** เพื่อไม่ให้ปนกับม้วนถ่ายจริง

## สิ่งที่ยังต้องรอทดสอบบนกล้องจริง
ดูรายละเอียดครบถ้วนใน [docs/architecture-s-prototype.md](docs/architecture-s-prototype.md) **§7**:
- บูต CHDK 1.7.0 และรัน `scripts/mfilm_probe.lua` วัด `Free Memory / system / ARAM / EXMEM` จริงในโหมด Playback และ Rec
- ยืนยันการเขียน `ROLL_001.TXT` (`O_EXCL`/`O_APPEND`) และ atomic `.TMP → .JPG` ใน FAT32 บน G7 X / G5 X
- ตรวจจอ XIMR `360×240` / จาน 32 สี, ปุ่มกด (`ALT`, `MENU`, `SET`, วงแหวน), ตัวถอด CR2 Lossless JPEG บนกล้องจริง และเกณฑ์ Gate C ล้าง S ติดต่อกัน 5 ภาพ + ปิดเปิดกล้องแล้วถ่ายต่อได้
