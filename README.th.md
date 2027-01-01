<div align="center">

<img src="docs/images/mfilm.png" width="112" alt="M-Film">

# M-Film CHDK

**ถ่ายกล้อง Canon PowerShot ให้ได้ฟีลกล้องฟิล์ม**

M-Film บนกล้อง **Canon PowerShot**: เลือกฟิล์ม ถ่ายให้หมดม้วน ล้างรูปในกล้อง และเก็บไฟล์ `.CR2` RAW ไว้ครบเหมือนเดิม

[![ดาวน์โหลดสำหรับ G7 X Mark II, G7 X, G16 และ G15: 0.1.5 Full](https://img.shields.io/badge/G7%20X%20Mark%20II%20%C2%B7%20G7%20X%20%C2%B7%20G16%20%C2%B7%20G15-0.1.5%20Full-eca834?style=for-the-badge&labelColor=181614)](https://github.com/HNGSeries/mfilm-canon-film-simulation-CHDK/releases/tag/v0.1.5)
[![ดาวน์โหลดสำหรับ PowerShot รุ่นอื่น: 0.1.5 Beta](https://img.shields.io/badge/PowerShot%20%E0%B8%A3%E0%B8%B8%E0%B9%88%E0%B8%99%E0%B8%AD%E0%B8%B7%E0%B9%88%E0%B8%99-0.1.5%20Beta-181614?style=for-the-badge&labelColor=181614)](https://github.com/HNGSeries/mfilm-canon-film-simulation-CHDK/releases/tag/v0.1.5-beta)

[![ส่งรายงานผลทดสอบ](https://img.shields.io/badge/%E0%B8%AA%E0%B9%88%E0%B8%87-Test%20Report-3b352f?logo=github&logoColor=eca834)](https://github.com/HNGSeries/mfilm-canon-film-simulation-CHDK/issues/new?template=camera-test-report.yml)
[![CHDK 1.7.0](https://img.shields.io/badge/CHDK-1.7.0%20%E0%B9%80%E0%B8%97%E0%B9%88%E0%B8%B2%E0%B8%99%E0%B8%B1%E0%B9%89%E0%B8%99-3b352f)](https://mighty-hoernsche.de/trunk/)
[![กล้องเป้าหมาย: 10 รุ่น](https://img.shields.io/badge/%E0%B8%81%E0%B8%A5%E0%B9%89%E0%B8%AD%E0%B8%87-10%20PowerShots-3b352f)](#กล้องที่รองรับ)
[![ฟิล์ม: 79 แบบ](https://img.shields.io/badge/%E0%B8%9F%E0%B8%B4%E0%B8%A5%E0%B9%8C%E0%B8%A1-79-3b352f)](https://github.com/HNGSeries/mfilm-canon-film-simulation/blob/main/FILMS.md)
[![สัญญาอนุญาต: GPL-2.0](https://img.shields.io/badge/license-GPL--2.0-3b352f)](LICENSE)

[English](README.md) · **ภาษาไทย** · [กล้องของฉันใช้ตัวไหน](#กล้องของฉันใช้ตัวไหน) · [ตัวเต็ม](#g7-x-mark-ii-g7-x-g16-และ-g15-015-full) · [รุ่นอื่น](#powershot-รุ่นอื่น-015-beta) · [กล้องที่รองรับ](#กล้องที่รองรับ) · [โมดูลตัวเก่า](#โมดูลตัวเก่า) · [สำหรับนักพัฒนา](#สำหรับนักพัฒนา)

<br>

<img src="docs/images/core-g7x2.png" width="100%" alt="M-Film บน G7 X Mark II (ภาพจาก PC) แถวละหนึ่งหน้าตา: Touchable, Classic, Dial, MLite">

</div>

## กล้องของฉันใช้ตัวไหน

| กล้อง | เวอร์ชัน | ได้อะไร |
|---|---|---|
| **G7 X Mark II** เฟิร์มแวร์ 1.01 | [**0.1.5 Full**](https://github.com/HNGSeries/mfilm-canon-film-simulation-CHDK/releases/tag/v0.1.5) | เปิดกล้อง กด Wi-Fi เข้า M-Film ได้เลย ฟิล์ม 79 แบบ แตะจอได้ เลือกหน้าตาได้ 4 แบบ ล้างรูปได้ถึง 2736 x 1824 ลองบนกล้องจริงแล้ว (0.1.2 Full) |
| **G7 X**, **G16** และ **G15** | [**0.1.5 Full**](https://github.com/HNGSeries/mfilm-canon-film-simulation-CHDK/releases/tag/v0.1.5) | M-Film ตัวเดียวกัน ใช้ปุ่มกด ฟิล์ม 79 แบบ หน้าตา 2 แบบ ล้างรูปได้ 3 ขนาด ลองบนกล้องจริงแล้ว (0.1.3 และ 0.1.4) |
| **G5 X, S110, G1 X, SX50 HS, G12, S95** | [**0.1.5 Beta**](https://github.com/HNGSeries/mfilm-canon-film-simulation-CHDK/releases/tag/v0.1.5-beta) | M-Film ตัวเดียวกัน เปิดกล้อง กดปุ่มเดียวก็เข้า ฟิล์ม 79 แบบ หน้าตา 2 แบบ ล้างรูปได้ 3 ขนาด สำหรับผู้ทดสอบ 6 รุ่นนี้ยังรอคนยืนยันบนกล้องจริง |
| G7 X Mark II เฟิร์มแวร์ 1.10 หรือ 1.20 | [0.1.2 Beta](https://github.com/HNGSeries/mfilm-canon-film-simulation-CHDK/releases/tag/v0.1.2-beta) | [โมดูลตัวเก่า](#โมดูลตัวเก่า)ในเมนู CHDK ยังไม่ได้ลองบนกล้องที่ใช้เฟิร์มแวร์นี้ |

กล้องแต่ละรุ่นมี zip ของตัวเอง และใช้ข้ามรุ่นไม่ได้ ไม่ว่าใช้ตัวไหน ให้ก๊อปรูปออกจากการ์ดก่อนเสมอ

---

## G7 X Mark II, G7 X, G16 และ G15: 0.1.5 Full

[M-Film core](chdk/core/README.md) ทำให้การ์ดใบนั้นเป็น M-Film อย่างเดียว เป็นตัวเดียวกับบน[กล้อง Canon EOS](https://github.com/HNGSeries/mfilm-canon-film-simulation) (0.3.0) ทั้งห้องมืด หน้าดูรูป อนิเมชั่น ฟิล์ม 79 แบบ และ 25 ภาษา

### G7 X Mark II

- **หน้าตา 4 แบบ:** *Touchable* ปุ่มใหญ่สำหรับนิ้ว, *Classic* เหมือนบนกล้อง EOS, *Dial* วงแหวนใหญ่วงเดียวทำทุกอย่าง, *MLite* เบาที่สุด เห็นป้ายฟิล์มทีละม้วน ทุกแบบใช้ได้ทั้งปุ่ม วงแหวน และนิ้ว
- **ขนาดรูปที่ล้าง:** Small (720 x 480), Medium (1824 x 1216), Large (2736 x 1824) และแก้ความโค้งกับขอบดำของเลนส์ให้แล้ว
- **สิ่งที่ไม่มี:** เมนู สคริปต์ และโมดูลของ CHDK ส่วนสีใน LiveView เป็นสีของ Canon สีฟิล์มอยู่ในรูปที่ล้าง

**วิธีลง** (ไม่ได้เขียนอะไรลงในตัวกล้อง ทุกอย่างอยู่บนการ์ด)

1. ใช้การ์ด **ไม่เกิน 32 GB** ฟอร์แมตในกล้อง
2. ทำครั้งเดียวต่อการ์ด: โหลด CHDK 1.7.0 แบบ full ของ `g7x2` `101a` จาก <https://mighty-hoernsche.de/trunk/> แล้วก๊อปแค่ไฟล์ `PS.FI2` ลงการ์ด (การ์ดยังไม่ล็อก) เปิดกล้องด้วยปุ่ม **ดูภาพ (Playback)** กด **MENU** เลือกข้อสุดท้าย *Firm Update...* จากนั้นกด **Wi-Fi**, **MENU** > *Miscellaneous Stuff* > *SD Card* > *Make Card Bootable...*
3. แตก zip ของ M-Film ลงการ์ด ให้ `DISKBOOT.BIN` กับโฟลเดอร์ `MFILM` อยู่ชั้นนอกสุด
4. เลื่อนล็อกการ์ดไปที่ **LOCK** แล้วเปิดกล้อง ตั้งคุณภาพไฟล์เป็น RAW หรือ RAW + JPEG และเปิด *Touch Operation*

**อยากกลับเป็น Canon ปกติ:** เลื่อนล็อกการ์ดกลับ หรือใช้การ์ดใบอื่น รายละเอียดทุกปุ่มและทุกท่าแตะ (ภาษาอังกฤษ): [docs/G7XMARKII-TEST.md](docs/G7XMARKII-TEST.md)

### G7 X, G16 และ G15

มีเจ้าของกล้องลองแล้วทุกรุ่น คือ G7 X เฟิร์มแวร์ 1.00d ([#11](https://github.com/HNGSeries/mfilm-canon-film-simulation-CHDK/issues/11)), G16 เฟิร์มแวร์ 1.01c ([#9](https://github.com/HNGSeries/mfilm-canon-film-simulation-CHDK/issues/9)) กับ 1.01a ([#17](https://github.com/HNGSeries/mfilm-canon-film-simulation-CHDK/issues/17)) และ G15 เฟิร์มแวร์ 1.00b ([#16](https://github.com/HNGSeries/mfilm-canon-film-simulation-CHDK/issues/16)) ใส่ฟิล์ม ถ่าย และล้างรูปในกล้องได้ถึงขนาด *Large* ปิดแล้วเปิดกล้องใหม่ ม้วนเดิมยังอยู่ครบ

- **เหมือนบน G7 X Mark II:** ห้องมืด หน้าดูรูป อนิเมชั่น ฟิล์ม 79 แบบ 25 ภาษา และแก้ความโค้งของเลนส์ให้ทุกรูป
- **หน้าตา 2 แบบ:** *Classic* และ *MLite* G7 X กับ G16 เปิดมาเป็น *Classic* ส่วน G15 เปิดมาเป็น *MLite* สลับได้ที่ Settings > Look
- **G7 X ใช้ได้เฉพาะปุ่ม** M-Film ยังอ่านทัชสกรีนของรุ่นนี้ไม่ได้ ขาดแค่ [log หนึ่งไฟล์จากกล้องจริง](docs/POWERSHOTS.md#5-what-is-not-there)

**วิธีลง:** G15 ทำตามขั้นตอนของ[รุ่นอื่น](#powershot-รุ่นอื่น-015-beta)ด้านล่างได้เลย ส่วน G7 X และ G16 ใช้การ์ดไม่เกิน 32 GB ทำให้การ์ดเปิดกล้องได้ครั้งเดียวด้วยโปรแกรม [CHIMP](https://github.com/CHDKUtil/CHIMP/releases/) บน Windows แล้วทำข้อ 3 และ 4 ของ[รุ่นอื่น](#powershot-รุ่นอื่น-015-beta)ด้านล่าง

---

## PowerShot รุ่นอื่น: 0.1.5 Beta

> [!WARNING]
> **สำหรับผู้ทดสอบ: G5 X, S110, G1 X, SX50 HS, G12 และ S95** บน S110 ตัว 0.1.3 Beta ล้างรูปแล้วขึ้นว่าแรมไม่พอ ([#10](https://github.com/HNGSeries/mfilm-canon-film-simulation-CHDK/issues/10)) ตั้งแต่ 0.1.4 M-Film ใช้แรมน้อยลง แต่ยังไม่มีใครยืนยันบน S110 จริง รุ่นที่เหลือทดสอบกับกล้องจำลองบนคอมเท่านั้น ใช้การ์ด SD สำรอง และก๊อปรูปออกก่อนเสมอ M-Film เปิดไฟล์ `.CR2` แบบอ่านอย่างเดียว

<img src="docs/images/core-nine.png" width="100%" alt="M-Film บน PowerShot อีก 9 รุ่น (ภาพจาก PC): หน้าแรก เลือกฟิล์ม ห้องมืด และตั้งค่า แถวบนคือ Classic แถวล่างคือ MLite">

- **เหมือนบน G7 X Mark II:** ห้องมืด หน้าดูรูป อนิเมชั่น ฟิล์ม 79 แบบ 25 ภาษา และแก้ความโค้งของเลนส์ให้ทุกรูป
- **หน้าตา 2 แบบ:** *Classic* เหมือนบนกล้อง EOS และ *MLite* เบาที่สุด G5 X เปิดมาเป็น *Classic* ส่วนรุ่นเก่ากว่าเปิดมาเป็น *MLite* สลับได้ที่ Settings > Look
- **ยังไม่มี:** ทัชสกรีนของ G5 X ขาดแค่ [log หนึ่งไฟล์จากกล้องจริง](docs/POWERSHOTS.md#5-what-is-not-there)

**วิธีลง** (ไม่ได้เขียนอะไรลงในตัวกล้อง ทุกอย่างอยู่บนการ์ด)

1. ใช้การ์ด **ไม่เกิน 32 GB** ฟอร์แมตในกล้อง (**G12 กับ S95: ไม่เกิน 2 GB**)
2. ทำครั้งเดียวต่อการ์ด: โหลด CHDK 1.7.0 แบบ full ให้ตรงรุ่นและเฟิร์มแวร์จาก <https://mighty-hoernsche.de/trunk/> แล้วก๊อปแค่ไฟล์ `PS.FI2` ลงการ์ด (การ์ดยังไม่ล็อก) เปิดกล้องด้วยปุ่ม **ดูภาพ (Playback)** กด **MENU** เลือกข้อสุดท้าย *Firm Update...* จากนั้นกดปุ่มเข้า CHDK (**S** ส่วน G5 X กด **Wi-Fi** และ S110 กด **Playback**) แล้ว **MENU** > *Miscellaneous Stuff* > *SD Card* > *Make Card Bootable...*
3. แตก zip ของกล้องคุณ ก๊อปโฟลเดอร์ `MFILM` กับ `DISKBOOT.BIN` จากโฟลเดอร์ที่ตรงกับ **เฟิร์มแวร์ของคุณ** ไปไว้ชั้นนอกสุดของการ์ด
4. เลื่อนล็อกการ์ดไปที่ **LOCK** แล้วเปิดกล้อง ตั้งคุณภาพไฟล์เป็น RAW หรือ RAW + JPEG แล้วกดปุ่มเข้า M-Film ตามตารางด้านล่าง

**อยากกลับเป็น Canon ปกติ:** เลื่อนล็อกการ์ดกลับ หรือใช้การ์ดใบอื่น รายละเอียดทุกปุ่ม (ภาษาอังกฤษ): [docs/POWERSHOTS.md](docs/POWERSHOTS.md)

### ช่วยเราทดสอบ

ถ้าคุณมีกล้องรุ่นเหล่านี้ ลองตาม[รายการทดสอบ](docs/POWERSHOTS.md#6-test) แล้วส่ง `MFILM/MFILM.LOG` จากการ์ดมาทาง[ฟอร์มส่งรายงาน](https://github.com/HNGSeries/mfilm-canon-film-simulation-CHDK/issues/new?template=camera-test-report.yml) ไม่ว่าจะใช้ได้หรือไม่ จะช่วยเราได้มากกว่าการทดสอบบน PC ทุกแบบ

> [!NOTE]
> **Darkrooms (ไม่บังคับ):** ตั้งแต่ 0.3.1 อ่านไฟล์ RAW ของ G7 X, G5 X และ G15 ได้ แต่ตรวจกับไฟล์ตัวอย่างเท่านั้น ยังไม่ได้ลองกับม้วนที่ถ่ายด้วย M-Film บน PowerShot

---

## กล้องที่รองรับ

ดู**ชื่อรุ่นและเลขเฟิร์มแวร์**ให้ตรงก่อนลง `DISKBOOT.BIN` แต่ละไฟล์ใช้ได้กับเฟิร์มแวร์ที่ระบุเท่านั้น วิธีดูเลขเฟิร์มแวร์: [docs/POWERSHOTS.md](docs/POWERSHOTS.md#1-your-camera)

| กล้อง | เฟิร์มแวร์ | ปุ่มเข้า M-Film | หน้าตา | รูปใหญ่สุด | เวอร์ชัน | ลองบนกล้องจริง |
|---|---|---|---|---|---|---|
| **G7 X Mark II** | 1.01a, 1.01b | Wi-Fi | Touchable, Classic, Dial, MLite | 2736 x 1824 | **Full** | ✅ **แล้ว** (1.01b) |
| **G7 X** | 1.00b, 1.00c, 1.00d | Wi-Fi | Classic, MLite | 2736 x 1824 | **Full** | ✅ **แล้ว** (1.00d, [#11](https://github.com/HNGSeries/mfilm-canon-film-simulation-CHDK/issues/11)) ยังไม่มีทัช |
| **G5 X** | 1.00c, 1.01a - 1.01e, 1.10a | Wi-Fi | Classic, MLite | 2736 x 1824 | Beta | 🧪 รอผู้ทดสอบ |
| **G16** | 1.00h, 1.01a, 1.01b, 1.01c | S | Classic, MLite | 2000 x 1333 | **Full** | ✅ **แล้ว** (1.01c, [#9](https://github.com/HNGSeries/mfilm-canon-film-simulation-CHDK/issues/9) และ 1.01a, [#17](https://github.com/HNGSeries/mfilm-canon-film-simulation-CHDK/issues/17)) |
| **G15** | 1.00b, 1.00e | S | MLite, Classic | 2000 x 1333 | **Full** | ✅ **แล้ว** (1.00b, [#16](https://github.com/HNGSeries/mfilm-canon-film-simulation-CHDK/issues/16)) |
| **S110** | 1.01b, 1.02b, 1.03a | RING FUNC. | MLite, Classic | 2000 x 1333 | Beta | 🧪 ตัว 0.1.3 แรมไม่พอล้างรูป ใช้แรมน้อยลงตั้งแต่ 0.1.4 รอคนยืนยัน ([#10](https://github.com/HNGSeries/mfilm-canon-film-simulation-CHDK/issues/10)) |
| **G1 X** | 1.00e, 1.00f, 1.00g, 1.01a | S | MLite, Classic | 2176 x 1450 | Beta | 🧪 รอผู้ทดสอบ |
| **SX50 HS** | 1.00b, 1.00c | S | MLite, Classic | 2000 x 1333 | Beta | 🧪 รอผู้ทดสอบ |
| **G12** | 1.00c, 1.00e, 1.00f, 1.00g | S | MLite, Classic | 1824 x 1216 | Beta | 🧪 รอผู้ทดสอบ |
| **S95** | 1.00e, 1.00h, 1.00i, 1.00k | S | MLite, Classic | 1824 x 1216 | Beta | 🧪 เคยลองแค่โมดูลตัวเก่า แรมไม่พอล้างรูป ([#2](https://github.com/HNGSeries/mfilm-canon-film-simulation-CHDK/issues/2)) |

<sub>รูปที่ล้างเป็นสัดส่วน 3:2 เสมอเหมือนฟิล์ม กล้องเซนเซอร์ 4:3 จะใช้ส่วนกลางของภาพ และนับเฉพาะไฟล์ `.CR2`</sub>

---

## โมดูลตัวเก่า

ก่อนหน้านี้ถึง [0.1.2 Beta](https://github.com/HNGSeries/mfilm-canon-film-simulation-CHDK/releases/tag/v0.1.2-beta) กล้อง 9 รุ่นนี้ใช้โมดูลตัวเล็กชื่อ `MFILM.FLT` ในเมนูของ CHDK 1.7.0 มีฟิล์ม 8 แบบ รูปขนาด 720 x 480 ตอนนี้ M-Film ด้านบนมาแทนแล้ว เหลือแค่ **G7 X Mark II เฟิร์มแวร์ 1.10 หรือ 1.20** ที่ยังมีแต่โมดูลนี้ และยังไม่มีใครลอง

ยังไม่มีกล้องไหนล้างรูปด้วยโมดูลนี้จนจบได้ ตอน `v0.1.0-alpha.1` ผู้ทดสอบบน S95 และ G15 โหลดฟิล์มและนับเฟรมได้ แต่ล้างรูปไม่จบ S95 แรมไม่พอ ([#2](https://github.com/HNGSeries/mfilm-canon-film-simulation-CHDK/issues/2)) ส่วน G15 ติดตอนบันทึก ([#5](https://github.com/HNGSeries/mfilm-canon-film-simulation-CHDK/issues/5)) คู่มือ: [docs/TESTING.md](docs/TESTING.md) หลักการทำงาน: [docs/chdk-module.md](docs/chdk-module.md) (ภาษาอังกฤษทั้งคู่)

---

## สำหรับนักพัฒนา

| หัวข้อ | เอกสารภาษาอังกฤษ |
|---|---|
| M-Film core: มีอะไรข้างใน และวิธีบิลด์ | [chdk/core/README.md](chdk/core/README.md) |
| โมดูลตัวเก่า: การบิลด์ โครงสร้างการ์ด และหน้าจอเมนู | [docs/chdk-module.md](docs/chdk-module.md) |
| โมดูลตัวเก่า: กระบวนการล้างภาพขนาด S เกณฑ์ RAM และผลวัดบน PC | [docs/architecture-s-prototype.md](docs/architecture-s-prototype.md) |
| บันทึกแต่ละรุ่น | [0.1.5 Full](docs/release-notes/v0.1.5.md), [0.1.5 Beta](docs/release-notes/v0.1.5-beta.md), [0.1.4 Full](docs/release-notes/v0.1.4.md), [0.1.4 Beta](docs/release-notes/v0.1.4-beta.md), [0.1.3 Beta](docs/release-notes/v0.1.3-beta.md), [0.1.2 Full](docs/release-notes/v0.1.2.md), [0.1.2 Beta](docs/release-notes/v0.1.2-beta.md), [0.1.0-alpha.1](docs/release-notes/v0.1.0-alpha.1.md) |

<details>
<summary><strong>โมดูลตัวเก่า: เกณฑ์หน่วยความจำ (Mode B / Mode C) และผลวัดบน PC</strong></summary>
<br>

| โหมด | RAM ว่างในโมดูล | RAM ว่างตอนรัน Probe (กันไว้ 120 KB) | บล็อกว่างใหญ่สุด | `system` heap |
|---|---:|---:|---:|---:|
| B (`720 × 480`) | >= 1,024 KB | >= 1,144 KB | >= 140 KB | >= 400 KB |
| C (`540 × 360`) | >= 768 KB | >= 888 KB | >= 110 KB | >= 400 KB |

หากต่ำกว่าโหมด C ระบบจะปฏิเสธด้วยรหัส `E-MEM` ค่าสูงสุดที่วัดบน PC จากไฟล์ `.CR2` จริงครบ 10 รุ่นคือ 366,237 B (358 KB) ในโหมด B และ 257,877 B (252 KB) ในโหมด C ส่วน `MFILM.FLT` รุ่นปล่อยใช้ RAM ตอนโหลด 57,180 B (`d6`), 57,468 B (`d7`) และ 71,804 B (`d45`)

</details>

<details>
<summary><strong>โมดูลตัวเก่า: คำเตือนการใช้สคริปต์ตรวจสอบ <code>MFILMPRB.LUA</code> (<code>scripts/mfilm_probe.lua</code>)</strong></summary>
<br>

- **ค่าเริ่มต้น (`t=0`):** อ่านค่าและบันทึกเฉพาะ `A/MFILM/PROBE.LOG` ไม่สร้างไฟล์ม้วน
- **โหมดทดสอบเขียนม้วน (`t=1`):** สร้างไฟล์จำลอง `ROLL_001.TXT` ในโฟลเดอร์ภาพปัจจุบัน (จะข้ามหากมีอยู่แล้ว) **กรุณาลบ `ROLL_001.TXT` จำลองทิ้งหลังทดสอบเสร็จ** เพื่อไม่ให้ปนกับม้วนจริง
- แนะนำให้รันอย่างละ 1 ครั้งในโหมด Playback และโหมด Record

</details>

<details>
<summary><strong>ชุดทดสอบบน PC และการบิลด์โมดูล</strong></summary>
<br>

```powershell
python tests/run_pc_tests.py
```

รายละเอียดตัวแปรเสริม (`MFILM_DARKROOMS_DIR`, `MF_CR2_DIR`, `MF_LUT_PATH`, `CHDK_SRC`) โครงสร้างโฟลเดอร์ และรายการตรวจ Gate C บนกล้องจริง ดูฉบับเต็มได้ใน [README.md](README.md#for-developers)

</details>

---

## โปรเจกต์ในเครือ M-Film

- **[M-Film (Canon EOS / Magic Lantern)](https://github.com/HNGSeries/mfilm-canon-film-simulation)** — สำหรับกล้อง Canon EOS ที่ใช้ Magic Lantern (แยก repo)
- **[Darkrooms](https://github.com/HNGSeries/Darkrooms-app)** — โปรแกรมล้างฟิล์มความละเอียดเต็มบนคอมพิวเตอร์ (ตั้งแต่ 0.3.1 อ่านไฟล์ RAW ของ G7 X, G5 X และ G15 ได้)

## สัญญาอนุญาต (License)

เผยแพร่ภายใต้ **GNU General Public License เวอร์ชัน 2 (GPLv2)** เช่นเดียวกับ CHDK ดูรายละเอียดใน [LICENSE](LICENSE)
ตารางสี `LOOK00.LUT`, `LOOK02.LUT` และ `LOOK03.LUT` ดัดแปลงจาก [spektrafilm](https://github.com/andreavolpato/spektrafilm) ภายใต้ **CC BY-SA 4.0** (ดู [scripts/release/LUT-NOTICE.txt](scripts/release/LUT-NOTICE.txt))
