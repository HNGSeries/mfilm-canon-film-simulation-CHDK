<div align="center">

<img src="docs/images/mfilm.png" width="112" alt="M-Film">

# M-Film CHDK

**ถ่ายกล้อง Canon PowerShot ให้ได้ฟีลกล้องฟิล์ม**

M-Film บนกล้อง **Canon PowerShot**: เลือกฟิล์ม ถ่ายให้หมดม้วน ล้างรูปในกล้อง และเก็บไฟล์ `.CR2` RAW ไว้ครบเหมือนเดิม

[![ดาวน์โหลดสำหรับ G7 X Mark II: 0.1.2 Full](https://img.shields.io/badge/G7%20X%20Mark%20II-0.1.2%20Full-eca834?style=for-the-badge&labelColor=181614)](https://github.com/HNGSeries/mfilm-canon-film-simulation-CHDK/releases/tag/v0.1.2)
[![ดาวน์โหลดสำหรับ PowerShot รุ่นอื่น: 0.1.2 Beta](https://img.shields.io/badge/PowerShot%20%E0%B8%A3%E0%B8%B8%E0%B9%88%E0%B8%99%E0%B8%AD%E0%B8%B7%E0%B9%88%E0%B8%99-0.1.2%20Beta-181614?style=for-the-badge&labelColor=181614)](https://github.com/HNGSeries/mfilm-canon-film-simulation-CHDK/releases/tag/v0.1.2-beta)

[![ส่งรายงานผลทดสอบ](https://img.shields.io/badge/%E0%B8%AA%E0%B9%88%E0%B8%87-Test%20Report-3b352f?logo=github&logoColor=eca834)](https://github.com/HNGSeries/mfilm-canon-film-simulation-CHDK/issues/new?template=camera-test-report.yml)
[![CHDK 1.7.0](https://img.shields.io/badge/CHDK-1.7.0%20%E0%B9%80%E0%B8%97%E0%B9%88%E0%B8%B2%E0%B8%99%E0%B8%B1%E0%B9%89%E0%B8%99-3b352f)](https://mighty-hoernsche.de/trunk/)
[![กล้องเป้าหมาย: 10 รุ่น](https://img.shields.io/badge/%E0%B8%81%E0%B8%A5%E0%B9%89%E0%B8%AD%E0%B8%87-10%20PowerShots-3b352f)](#กล้องที่รองรับ)
[![ฟิล์ม: Full 79 / Beta 8](https://img.shields.io/badge/%E0%B8%9F%E0%B8%B4%E0%B8%A5%E0%B9%8C%E0%B8%A1-79%20%C2%B7%20Beta%208-3b352f)](#ฟิล์มทั้ง-8-ชนิดของรุ่น-beta)
[![สัญญาอนุญาต: GPL-2.0](https://img.shields.io/badge/license-GPL--2.0-3b352f)](LICENSE)

[English](README.md) · **ภาษาไทย** · [กล้องของฉันใช้ตัวไหน](#กล้องของฉันใช้ตัวไหน) · [G7 X Mark II](#g7-x-mark-ii-012-full) · [รุ่นอื่น](#powershot-รุ่นอื่น-012-beta) · [กล้องที่รองรับ](#กล้องที่รองรับ) · [ข้อจำกัดของ Beta](#ข้อจำกัดของรุ่น-beta) · [สำหรับนักพัฒนา](#สำหรับนักพัฒนา)

<br>

<img src="docs/images/core-g7x2.png" width="100%" alt="M-Film บน G7 X Mark II (ภาพจาก PC) แถวละหนึ่งหน้าตา: Touchable, Classic, Dial, MLite">

</div>

## กล้องของฉันใช้ตัวไหน

| กล้อง | เวอร์ชัน | ได้อะไร |
|---|---|---|
| **G7 X Mark II** เฟิร์มแวร์ 1.01 | [**0.1.2 Full**](https://github.com/HNGSeries/mfilm-canon-film-simulation-CHDK/releases/tag/v0.1.2) | เปิดกล้อง กด Wi-Fi เข้า M-Film ได้เลย ฟิล์ม 79 แบบ แตะจอได้ เลือกหน้าตาได้ 4 แบบ ล้างรูปได้ถึง 2736 x 1824 ลองบนกล้องจริงแล้ว |
| **G7 X, G5 X, G16, G15, S110, G1 X, SX50 HS, G12, S95** | [**0.1.2 Beta**](https://github.com/HNGSeries/mfilm-canon-film-simulation-CHDK/releases/tag/v0.1.2-beta) | โมดูลตัวเล็ก เปิดจากเมนู CHDK ฟิล์ม 8 แบบ รูปขนาด 720 x 480 สำหรับผู้ทดสอบ ยังไม่มีกล้องไหนล้างรูปจนจบได้ |
| G7 X Mark II เฟิร์มแวร์ 1.10 หรือ 1.20 | [0.1.2 Beta](https://github.com/HNGSeries/mfilm-canon-film-simulation-CHDK/releases/tag/v0.1.2-beta) | โมดูลเดียวกัน ยังไม่ได้ลองบนกล้องที่ใช้เฟิร์มแวร์นี้ |

สองตัวนี้ใช้แทนกันไม่ได้ และไม่ว่าใช้ตัวไหน ให้ก๊อปรูปออกจากการ์ดก่อนเสมอ

---

## G7 X Mark II: 0.1.2 Full

[M-Film core](chdk/core/README.md) ทำให้การ์ดใบนั้นเป็น M-Film อย่างเดียว เป็นตัวเดียวกับบน[กล้อง Canon EOS](https://github.com/HNGSeries/mfilm-canon-film-simulation) (0.3.0) ทั้งห้องมืด หน้าดูรูป อนิเมชั่น ฟิล์ม 79 แบบ และ 25 ภาษา

- **หน้าตา 4 แบบ:** *Touchable* ปุ่มใหญ่สำหรับนิ้ว, *Classic* เหมือนบนกล้อง EOS, *Dial* วงแหวนใหญ่วงเดียวทำทุกอย่าง, *MLite* เบาที่สุด เห็นป้ายฟิล์มทีละม้วน ทุกแบบใช้ได้ทั้งปุ่ม วงแหวน และนิ้ว
- **ขนาดรูปที่ล้าง:** Small (720 x 480), Medium (1824 x 1216), Large (2736 x 1824) และแก้ความโค้งกับขอบดำของเลนส์ให้แล้ว
- **สิ่งที่ไม่มี:** เมนู สคริปต์ และโมดูลของ CHDK ส่วนสีใน LiveView เป็นสีของ Canon สีฟิล์มอยู่ในรูปที่ล้าง

**วิธีลง** (ไม่ได้เขียนอะไรลงในตัวกล้อง ทุกอย่างอยู่บนการ์ด)

1. ใช้การ์ด **ไม่เกิน 32 GB** ฟอร์แมตในกล้อง
2. ทำครั้งเดียวต่อการ์ด: โหลด CHDK 1.7.0 แบบ full ของ `g7x2` `101a` จาก <https://mighty-hoernsche.de/trunk/> แล้วก๊อปแค่ไฟล์ `PS.FI2` ลงการ์ด (การ์ดยังไม่ล็อก) เปิดกล้องด้วยปุ่ม **ดูภาพ (Playback)** กด **MENU** เลือกข้อสุดท้าย *Firm Update...* จากนั้นกด **Wi-Fi**, **MENU** > *Miscellaneous Stuff* > *SD Card* > *Make Card Bootable...*
3. แตก zip ของ M-Film ลงการ์ด ให้ `DISKBOOT.BIN` กับโฟลเดอร์ `MFILM` อยู่ชั้นนอกสุด
4. เลื่อนล็อกการ์ดไปที่ **LOCK** แล้วเปิดกล้อง ตั้งคุณภาพไฟล์เป็น RAW หรือ RAW + JPEG และเปิด *Touch Operation*

**อยากกลับเป็น Canon ปกติ:** เลื่อนล็อกการ์ดกลับ หรือใช้การ์ดใบอื่น รายละเอียดทุกปุ่มและทุกท่าแตะ (ภาษาอังกฤษ): [docs/G7XMARKII-TEST.md](docs/G7XMARKII-TEST.md)

---

## PowerShot รุ่นอื่น: 0.1.2 Beta

> [!WARNING]
> **สำหรับผู้ทดสอบ ยังไม่มีกล้องไหนล้างรูปด้วยโมดูลนี้จนจบได้** ตอน `v0.1.0-alpha.1` ผู้ทดสอบบน S95 และ G15 เปิด M-Film โหลดฟิล์ม และนับเฟรมได้ แต่ล้างรูปไม่จบ S95 แรมไม่พอ ([#2](https://github.com/HNGSeries/mfilm-canon-film-simulation-CHDK/issues/2)) ส่วน G15 ติดตอนบันทึก ([#5](https://github.com/HNGSeries/mfilm-canon-film-simulation-CHDK/issues/5)) `0.1.2 Beta` มีตัวแก้ของทั้งสองรุ่น แต่ทดสอบบน PC เท่านั้น
> - **ใช้การ์ด SD สำรอง** และสำรองรูปออกก่อนเสมอ M-Film เปิดไฟล์ `.CR2` แบบอ่านอย่างเดียว และเขียนเฉพาะไฟล์ของตัวเอง
> - **ตั้งค่า File Numbering ในกล้องเป็น `Continuous`** เพื่อไม่ให้เลขไฟล์ซ้ำข้ามโฟลเดอร์
> - **ต้องใช้ CHDK 1.7.0** (ชุด `full` จาก trunk) ตรวจสอบแล้วกับ build **6358** ส่วน build 1.7.0 ที่ใหม่กว่าน่าจะโหลดได้แต่ยังไม่ยืนยัน **CHDK 1.6.x จะปฏิเสธไม่โหลดโมดูล**

<p align="center">
  <img src="docs/images/menu-preview-th.gif" width="720" alt="ภาพจำลองหน้าเมนู M-Film CHDK บนจอกล้อง 360x240 ตั้งแต่โหลดฟิล์มจนถึงล้างภาพขนาด S">
</p>

### ขั้นตอนการทำงาน

```mermaid
flowchart LR
    A["1. โหลดฟิล์ม<br/>(เมนู CHDK ALT)"] --> B["2. ถ่ายภาพ RAW<br/>(Canon .CR2)"]
    B --> C["3. เปิด M-Film<br/>(นับเฟรมและล้างขนาด S)"]
    C --> D["4. Darkrooms บนคอม<br/>(ไม่บังคับ)"]
```

- **เน้นเสถียรเป็นหลัก:** ไม่มีอนิเมชั่น เปลี่ยนหน้าทันที แสดงตัวเลขความคืบหน้า (`Step x of 4` และ `%`) เฉพาะตอนล้างและบันทึก พร้อมล็อกปุ่มทั้งหมดระหว่างเขียนไฟล์ลงการ์ด
- **ไม่แตะไฟล์ต้นฉบับ:** เปิด `.CR2` แบบอ่านอย่างเดียว ส่วนภาพ JPEG จะเก็บใน `MFILM/PRINTS/Rnnn/` โดยเขียนครั้งเดียวจากหน่วยความจำ กล้องที่แรมไม่พอจะเขียนลงไฟล์ชั่วคราว (`MF_0101S.TMP`) แล้วเปลี่ยนชื่อ
- **บันทึกข้อมูลม้วนเป็นมาตรฐาน:** เขียนไฟล์ `ROLL_nnn.TXT` ไว้คู่กับรูปใน `DCIM` โดยไม่เขียนทับม้วนเดิมที่มีอยู่ (`stat()` และ `O_EXCL`)
- **ชุดฟิล์มเสริม:** หากลงเฉพาะชุดหลักโดยไม่ลงชุดฟิล์มเสริม ทั้ง 8 ตัวเลือกยังใช้งานได้และจะได้ภาพโทนกลาง
- **ภาษาบนจอกล้อง:** เมนูและปุ่มบนจอกล้องเป็นภาษาอังกฤษ (ASCII) ล้วน เนื่องจากยังไม่ยืนยันฟอนต์ไทยบน CHDK

<p align="center">
  <img src="docs/images/ui-preview-strip-th.svg" width="100%" alt="ตัวอย่าง 3 หน้าจอหลักของ M-Film CHDK: Home, Load Film และ Developing">
</p>

### ช่วยเราทดสอบ

ถ้าคุณมีกล้องรุ่นเหล่านี้ ลองแล้วส่งไฟล์ log กลับมา จะช่วยเราได้มากกว่าการทดสอบบน PC ทุกแบบ

| ขั้นตอน | สิ่งที่ต้องทำ | ไฟล์และลิงก์ |
|---|---|---|
| **1. ดาวน์โหลด** | โหลด [0.1.2 Beta](https://github.com/HNGSeries/mfilm-canon-film-simulation-CHDK/releases/tag/v0.1.2-beta) | `mfilm-chdk-0.1.2-beta.zip` และชุดฟิล์มเสริม `-films.zip` (มีไฟล์ SHA-256 ให้ตรวจครบ) |
| **2. ติดตั้ง CHDK 1.7.0** | ติดตั้งชุด **full** ให้ตรงรุ่นกล้องและเวอร์ชันเฟิร์มแวร์ | [CHDK 1.7.0 Trunk](https://mighty-hoernsche.de/trunk/) (1.6.x โหลดไม่ได้) |
| **3. ทำตามคู่มือ** | รัน `MFILMPRB.LUA` (`t=0`) ในโหมดดูภาพและโหมดถ่ายภาพก่อน แล้วจึงโหลด `MFILM.FLT` ให้ตรงรุ่น DIGIC | [docs/TESTING.md](docs/TESTING.md) (ภาษาอังกฤษ) |
| **4. ส่งผลทดสอบ** | หากขั้นไหนไม่ผ่านให้หยุดตรงนั้นแล้วส่งเลข CHDK build กับ log มาให้ทีม | [ฟอร์มส่งรายงานทดสอบ](https://github.com/HNGSeries/mfilm-canon-film-simulation-CHDK/issues/new?template=camera-test-report.yml) พร้อมแนบ `MFILM/MFILM.LOG`, `MFILM/PROBE.LOG` และ `ROLL_nnn.TXT` |

> [!NOTE]
> **Darkrooms (ไม่บังคับ):** ตั้งแต่ 0.3.1 อ่านไฟล์ RAW ของ G7 X, G5 X และ G15 ได้ แต่ตรวจกับไฟล์ตัวอย่างเท่านั้น ยังไม่ได้ลองกับม้วนที่ถ่ายด้วย M-Film บน PowerShot

---

## กล้องที่รองรับ

รองรับ Canon PowerShot 10 รุ่น G7 X Mark II มีเวอร์ชันของตัวเอง ส่วนรุ่นอื่นใช้ไฟล์ `MFILM.FLT` ของรุ่น Beta ตามชิปประมวลผล กรุณาตรวจทั้ง **ชื่อรุ่นและเลขเฟิร์มแวร์** ให้ตรงกับ [ตารางรุ่นกล้องและโฟลเดอร์ดาวน์โหลด](docs/TESTING.md#2-check-your-camera-model-and-firmware) ก่อนติดตั้ง

| กล้อง | ชิปประมวลผล | ชุดไฟล์ | สถานะและความเสี่ยง | ไฟล์ RAW และพื้นที่ภาพ |
|---|---|---|---|---|
| **G7 X**, **G5 X** | DIGIC 6 | `d6` | 🧪 รอผู้ทดสอบ · **เสี่ยงต่ำ (แนะนำเริ่มรุ่นนี้)** | `.CR2` 12/14-bit ไม่แบ่งสไลซ์ · เต็มเฟรม 3:2 |
| **G16** | DIGIC 6 | `d6` | 🧪 รอผู้ทดสอบ · **เสี่ยงต่ำ (แนะนำเริ่มรุ่นนี้)** | `.CR2` 12-bit ไม่แบ่งสไลซ์ · ครอปกลาง 3:2 จาก 4:3 |
| **G15**, **S110** | DIGIC 5 | `d45` | 🧪 G15: โหลดฟิล์มและนับเฟรมได้ แต่บันทึกรูปไม่ได้ แก้แล้วใน 0.1.2 Beta ยังไม่ยืนยัน ([#5](https://github.com/HNGSeries/mfilm-canon-film-simulation-CHDK/issues/5)) ส่วน S110 รอผู้ทดสอบ · **เสี่ยงกลาง** | `.CR2` 12-bit แบบแบ่งสไลซ์ · ครอปกลาง 3:2 จาก 4:3 |
| **G1 X**, **SX50 HS** | DIGIC 5 | `d45` | 🧪 รอผู้ทดสอบ · **เสี่ยงกลาง** (อาจติดข้อจำกัด RAM) | `.CR2` 14/12-bit ไม่แบ่งสไลซ์ · ครอปกลาง 3:2 จาก 4:3 |
| **G12**, **S95** | DIGIC 4 | `d45` | 🧪 S95: โหลดฟิล์มและนับเฟรมได้ แต่แรมไม่พอล้างรูป แก้แล้วใน 0.1.2 Beta ยังไม่ยืนยัน ([#2](https://github.com/HNGSeries/mfilm-canon-film-simulation-CHDK/issues/2)) ส่วน G12 รอผู้ทดสอบ · **เสี่ยงสูง** (RAM น้อยและช้าที่สุด) | `.CR2` 12-bit แบบแบ่งสไลซ์ · ครอปกลาง 3:2 จาก 4:3 |
| **G7 X Mark II** | DIGIC 7 | [0.1.2 Full](#g7-x-mark-ii-012-full) ส่วนเฟิร์มแวร์ 1.10b / 1.20a ใช้ `d7` | ✅ **Full เฟิร์มแวร์ 1.01**: ถ่ายและล้างรูปบนกล้องจริงแล้ว (1.01b) อย่าใช้โมดูลของ `v0.1.0-alpha.1` กับรุ่นนี้ เพราะกล้องจะดับตอนบันทึก | `.CR2` 14-bit ไม่แบ่งสไลซ์ · เต็มเฟรม 3:2 |

<sub>ภาพที่ล้างจะเป็นสัดส่วน 3:2 เสมอ สำหรับเซนเซอร์ 4:3 ระบบจะครอปส่วนกลาง 3:2 และยังไม่อิงค่าสัดส่วนภาพในเมนูกล้อง (1:1 / 16:9 / 4:3)</sub>

---

## ฟิล์มทั้ง 8 ชนิดของรุ่น Beta

0.1.2 Full มี[ฟิล์ม 79 แบบ](https://github.com/HNGSeries/mfilm-canon-film-simulation/blob/main/FILMS.md) ส่วนรุ่น Beta มี 8 แบบนี้ โทนสีอยู่ในไฟล์เสริม `mfilm-chdk-0.1.2-beta-films.zip` (ใช้ตารางสีเดียวกับ M-Film EOS `v0.2.5` ดูรายละเอียดใน [scripts/release/LUT-NOTICE.txt](scripts/release/LUT-NOTICE.txt))

| ฟิล์ม | กระบวนการ | ไฟล์ตารางสี | แหล่งที่มาและสัญญาอนุญาต |
|---|---|---|---|
| **Portra 400** | C-41 | `LOOK00.LUT` | [spektrafilm](https://github.com/andreavolpato/spektrafilm) (CC BY-SA 4.0) |
| **CineStill 800T** | C-41 | `LOOK01.LUT` | โมเดลของ M-Film (GPL-2.0) |
| **Ektar 100** | C-41 | `LOOK02.LUT` | [spektrafilm](https://github.com/andreavolpato/spektrafilm) (CC BY-SA 4.0) |
| **Gold 200** | C-41 | `LOOK03.LUT` | [spektrafilm](https://github.com/andreavolpato/spektrafilm) (CC BY-SA 4.0) |
| **Superia 400** | C-41 | `LOOK04.LUT` | โมเดลของ M-Film (GPL-2.0) |
| **Velvia 50** | E-6 | `LOOK05.LUT` | โมเดลของ M-Film (GPL-2.0) |
| **HP5 Plus** | B&W | `LOOK06.LUT` | โมเดลของ M-Film (GPL-2.0) |
| **Tri-X 400** | B&W | `LOOK07.LUT` | โมเดลของ M-Film (GPL-2.0) |

---

## ข้อจำกัดของรุ่น Beta

- **ล้างบนกล้องได้เฉพาะขนาด S:** โหมด B ได้ภาพ `720 × 480` ส่วนโหมด C เป็นโหมดสำรองเมื่อ RAM น้อย ได้ภาพ `540 × 360` ขนาด **M** และ **L** จะขึ้นป้าย `IN DEV` และยังเลือกไม่ได้
- **การนับเฟรม:** โมดูล CHDK ทำงานเฉพาะตอนเปิดโหมด `ALT` ดังนั้นจะนับไฟล์ `.CR2` ใหม่เข้าม้วนทุกครั้งที่เปิด M-Film ([docs/chdk-module.md ข้อ 3.1](docs/chdk-module.md#31-frame-counting-review-note-n5)) ยังไม่มีตัวนับสดระหว่างถ่ายนอกโหมด `ALT`
- **ยังไม่มีภาพตัวอย่างหลังล้างบนจอกล้อง:** หน้า S10 จะแสดงชื่อและขนาดไฟล์ JPEG เพื่อประหยัด RAM (เปิดดูภาพบนคอมพิวเตอร์แทน)

---

## สำหรับนักพัฒนา

| หัวข้อ | เอกสารภาษาอังกฤษ |
|---|---|
| การบิลด์โมดูล โครงสร้างการ์ด และหน้าจอเมนู | [docs/chdk-module.md](docs/chdk-module.md) |
| กระบวนการล้างภาพขนาด S เกณฑ์ RAM และผลวัดบน PC | [docs/architecture-s-prototype.md](docs/architecture-s-prototype.md) |
| บันทึกแต่ละรุ่น | [0.1.2 Full](docs/release-notes/v0.1.2.md), [0.1.2 Beta](docs/release-notes/v0.1.2-beta.md), [0.1.0-alpha.1](docs/release-notes/v0.1.0-alpha.1.md) |

<details>
<summary><strong>เกณฑ์หน่วยความจำ (Mode B / Mode C) และผลวัดบน PC</strong></summary>
<br>

| โหมด | RAM ว่างในโมดูล | RAM ว่างตอนรัน Probe (กันไว้ 120 KB) | บล็อกว่างใหญ่สุด | `system` heap |
|---|---:|---:|---:|---:|
| B (`720 × 480`) | >= 1,024 KB | >= 1,144 KB | >= 140 KB | >= 400 KB |
| C (`540 × 360`) | >= 768 KB | >= 888 KB | >= 110 KB | >= 400 KB |

หากต่ำกว่าโหมด C ระบบจะปฏิเสธด้วยรหัส `E-MEM` ค่าสูงสุดที่วัดบน PC จากไฟล์ `.CR2` จริงครบ 10 รุ่นคือ 366,237 B (358 KB) ในโหมด B และ 257,877 B (252 KB) ในโหมด C ส่วน `MFILM.FLT` รุ่นปล่อยใช้ RAM ตอนโหลด 57,180 B (`d6`), 57,468 B (`d7`) และ 71,804 B (`d45`)

</details>

<details>
<summary><strong>คำเตือนการใช้สคริปต์ตรวจสอบ <code>MFILMPRB.LUA</code> (<code>scripts/mfilm_probe.lua</code>)</strong></summary>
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
