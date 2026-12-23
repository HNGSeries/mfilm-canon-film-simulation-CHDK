<div align="center">

<img src="docs/images/mfilm.png" width="112" alt="M-Film">

# M-Film CHDK

**ถ่ายกล้อง Canon PowerShot ให้ได้ฟีลกล้องฟิล์ม**

ซอฟต์แวร์ฝั่งกล้องสำหรับ **Canon PowerShot ที่รัน CHDK 1.7.0** ในเครือ M-Film<br>
เลือกฟิล์มเข้าม้วน ถ่ายไฟล์ `.CR2` RAW นับเฟรมและบันทึกข้อมูลม้วน ล้างภาพขนาด S บนกล้องได้ทันที และเก็บไฟล์ RAW เดิมไว้ครบสำหรับ **Darkrooms**

[![ดาวน์โหลด v0.1.0-alpha.1](https://img.shields.io/badge/%E0%B8%94%E0%B8%B2%E0%B8%A7%E0%B8%99%E0%B9%8C%E0%B9%82%E0%B8%AB%E0%B8%A5%E0%B8%94-v0.1.0--alpha.1-eca834?style=for-the-badge&labelColor=181614)](https://github.com/HNGSeries/mfilm-canon-film-simulation-CHDK/releases/tag/v0.1.0-alpha.1)
[![ส่งรายงานผลทดสอบ](https://img.shields.io/badge/%E0%B8%AA%E0%B9%88%E0%B8%87-Test%20Report-181614?style=for-the-badge&logo=github&logoColor=eca834)](https://github.com/HNGSeries/mfilm-canon-film-simulation-CHDK/issues/new?template=camera-test-report.yml)

[![สถานะ: Alpha (ทดสอบบน PC เท่านั้น)](https://img.shields.io/badge/%E0%B8%AA%E0%B8%96%E0%B8%B2%E0%B8%99%E0%B8%B0-alpha%20%C2%B7%20PC--tested%20only-c03030)](https://github.com/HNGSeries/mfilm-canon-film-simulation-CHDK/releases/tag/v0.1.0-alpha.1)
[![CHDK 1.7.0](https://img.shields.io/badge/CHDK-1.7.0%20%E0%B9%80%E0%B8%97%E0%B9%88%E0%B8%B2%E0%B8%99%E0%B8%B1%E0%B9%89%E0%B8%99-3b352f)](https://mighty-hoernsche.de/trunk/)
[![กล้องเป้าหมาย: 10 รุ่น](https://img.shields.io/badge/%E0%B8%81%E0%B8%A5%E0%B9%89%E0%B8%AD%E0%B8%87-10%20PowerShots-3b352f)](#กล้องที่รองรับ)
[![ฟิล์ม: 8 ชนิด](https://img.shields.io/badge/%E0%B8%9F%E0%B8%B4%E0%B8%A5%E0%B9%8C%E0%B8%A1-8%20%E0%B8%8A%E0%B8%99%E0%B8%B4%E0%B8%94-3b352f)](#ฟิล์มทั้ง-8-ชนิด)
[![สัญญาอนุญาต: GPL-2.0](https://img.shields.io/badge/license-GPL--2.0-3b352f)](LICENSE)

[English](README.md) · **ภาษาไทย** · [ช่วยเราทดสอบ](#ช่วยเราทดสอบ) · [ขั้นตอนการทำงาน](#ขั้นตอนการทำงาน) · [กล้องที่รองรับ](#กล้องที่รองรับ) · [ฟิล์ม 8 ชนิด](#ฟิล์มทั้ง-8-ชนิด) · [ข้อจำกัด v0](#ขอบเขตและข้อจำกัด-v0) · [สำหรับนักพัฒนา](#สำหรับนักพัฒนา)

<br>

<img src="docs/images/menu-preview-th.gif" width="720" alt="ภาพจำลองหน้าเมนู M-Film CHDK บนจอกล้อง 360x240 ตั้งแต่โหลดฟิล์มจนถึงล้างภาพขนาด S">

</div>

> [!WARNING]
> **รุ่นทดสอบ pre-release ยังไม่มีกล้อง PowerShot รุ่นไหนล้างรูปจนจบได้**
> ทุกส่วนใน `v0.1.0-alpha.1` สร้างและทดสอบบน PC เท่านั้น (ตรวจด้วยไฟล์ `.CR2` จริงครบทั้ง 10 รุ่น)
> - **ใช้การ์ด SD สำรอง** และสำรองรูปออกก่อนเสมอ M-Film เปิดไฟล์ `.CR2` แบบอ่านอย่างเดียวและเขียนเฉพาะไฟล์ของตัวเอง แต่ยังไม่เคยทดสอบการเขียนไฟล์บนกล้องจริง
> - **ตั้งค่า File Numbering ในกล้องเป็น `Continuous`** เพื่อไม่ให้เลขไฟล์ซ้ำข้ามโฟลเดอร์
> - **ต้องใช้ CHDK 1.7.0** (ชุด `full` จาก trunk) ตรวจสอบแล้วกับ build **6358** ส่วน build 1.7.0 ที่ใหม่กว่าน่าจะโหลดได้แต่ยังไม่ยืนยัน **CHDK 1.6.x จะปฏิเสธไม่โหลดโมดูล**

---

## ขั้นตอนการทำงาน

```mermaid
flowchart LR
    A["1. โหลดฟิล์ม<br/>(เมนู CHDK ALT)"] --> B["2. ถ่ายภาพ RAW<br/>(Canon .CR2)"]
    B --> C["3. เปิด M-Film<br/>(นับเฟรมและล้างขนาด S)"]
    C --> D["4. Darkrooms บนคอม<br/>(รองรับหลัง app-v0.3.0)"]
```

- **เน้นเสถียรเป็นหลัก:** ไม่มีอนิเมชั่น เปลี่ยนหน้าทันที แสดงตัวเลขความคืบหน้า (`Step x of 4` และ `%`) เฉพาะตอนล้างและบันทึก พร้อมล็อกปุ่มทั้งหมดระหว่างเขียนไฟล์ลงการ์ด
- **ไม่แตะไฟล์ต้นฉบับ:** เปิด `.CR2` แบบอ่านอย่างเดียว ส่วนภาพ JPEG จะเก็บใน `MFILM/PRINTS/Rnnn/` โดยเขียนลงไฟล์ชั่วคราว (`MF_0101S.TMP`) แล้วสลับชื่อผ่าน `.OLD` เพื่อกันไฟล์เสียหากไฟดับ
- **บันทึกข้อมูลม้วนเป็นมาตรฐาน:** เขียนไฟล์ `ROLL_nnn.TXT` ไว้คู่กับรูปใน `DCIM` โดยไม่เขียนทับม้วนเดิมที่มีอยู่ (`stat()` และ `O_EXCL`)
- **ชุดฟิล์มเสริม:** หากลงเฉพาะชุดหลักโดยไม่ลงชุดฟิล์มเสริม ทั้ง 8 ตัวเลือกยังใช้งานได้และจะได้ภาพโทนกลาง
- **ภาษาบนจอกล้องใน v0:** เมนูและปุ่มบนจอกล้องเป็นภาษาอังกฤษ (ASCII) ล้วน เนื่องจากยังไม่ยืนยันฟอนต์ไทยบน CHDK

<p align="center">
  <img src="docs/images/ui-preview-strip-th.svg" width="100%" alt="ตัวอย่าง 3 หน้าจอหลักของ M-Film CHDK: Home, Load Film และ Developing">
</p>

---

## ช่วยเราทดสอบ

ทีมงานยังไม่มีกล้อง PowerShot สำหรับทดสอบจริง หากคุณมีกล้อง 1 ใน 10 รุ่นด้านล่าง ใช้เวลาลองประมาณ 15 นาทีและส่งไฟล์ log กลับมา จะช่วยให้เรายืนยันการทำงานบนเครื่องจริงได้ทันที

| ขั้นตอน | สิ่งที่ต้องทำ | ไฟล์และลิงก์ |
|---|---|---|
| **1. ดาวน์โหลด** | โหลดรุ่นทดสอบ [v0.1.0-alpha.1](https://github.com/HNGSeries/mfilm-canon-film-simulation-CHDK/releases/tag/v0.1.0-alpha.1) | `mfilm-chdk-0.1.0-alpha.1.zip` และชุดฟิล์มเสริม `-films.zip` (มีไฟล์ SHA-256 ให้ตรวจครบ) |
| **2. ติดตั้ง CHDK 1.7.0** | ติดตั้งชุด **full** ให้ตรงรุ่นกล้องและเวอร์ชันเฟิร์มแวร์ | [CHDK 1.7.0 Trunk](https://mighty-hoernsche.de/trunk/) (1.6.x โหลดไม่ได้) |
| **3. ทำตามคู่มือ** | รัน `MFILMPRB.LUA` (`t=0`) ในโหมดดูภาพและโหมดถ่ายภาพก่อน แล้วจึงโหลด `MFILM.FLT` ให้ตรงรุ่น DIGIC | [docs/TESTING.md](docs/TESTING.md) (ภาษาอังกฤษ) |
| **4. ส่งผลทดสอบ** | หากขั้นไหนไม่ผ่านให้หยุดตรงนั้นแล้วส่งเลข CHDK build กับ log มาให้ทีม | [ฟอร์มส่งรายงานทดสอบ](https://github.com/HNGSeries/mfilm-canon-film-simulation-CHDK/issues/new?template=camera-test-report.yml) พร้อมแนบ `MFILM/MFILM.LOG`, `MFILM/PROBE.LOG` และ `ROLL_nnn.TXT` |

> [!NOTE]
> **เกี่ยวกับการนำเข้า Darkrooms:** โปรแกรม Darkrooms เวอร์ชันสาธารณะล่าสุด (`app-v0.3.0`) ยังอ่านไฟล์จากกล้องคอมแพกต์ไม่ได้ สามารถเปิดตรวจ `ROLL_nnn.TXT` ด้วยโปรแกรมอ่านข้อความบนคอมและข้ามขั้นตอน Darkrooms ไปก่อนได้

---

## กล้องที่รองรับ

รองรับ Canon PowerShot เป้าหมาย 10 รุ่น แยกเป็นไฟล์ `MFILM.FLT` 3 ชุดตามชิปประมวลผล กรุณาตรวจทั้ง **ชื่อรุ่นและเลขเฟิร์มแวร์** ให้ตรงกับ [ตารางรุ่นกล้องและโฟลเดอร์ดาวน์โหลด](docs/TESTING.md#2-check-your-camera-model-and-firmware) ก่อนติดตั้ง

| กล้อง | ชิปประมวลผล | ชุดไฟล์ | สถานะและความเสี่ยง | ไฟล์ RAW และพื้นที่ภาพ |
|---|---|---|---|---|
| **G7 X**, **G5 X** | DIGIC 6 | `d6` | 🧪 รอผู้ทดสอบ · **เสี่ยงต่ำ (แนะนำเริ่มรุ่นนี้)** | `.CR2` 12/14-bit ไม่แบ่งสไลซ์ · เต็มเฟรม 3:2 |
| **G16** | DIGIC 6 | `d6` | 🧪 รอผู้ทดสอบ · **เสี่ยงต่ำ (แนะนำเริ่มรุ่นนี้)** | `.CR2` 12-bit ไม่แบ่งสไลซ์ · ครอปกลาง 3:2 จาก 4:3 |
| **G15**, **S110** | DIGIC 5 | `d45` | 🧪 รอผู้ทดสอบ · **เสี่ยงกลาง** (อาจติดข้อจำกัด RAM) | `.CR2` 12-bit แบบแบ่งสไลซ์ · ครอปกลาง 3:2 จาก 4:3 |
| **G1 X**, **SX50 HS** | DIGIC 5 | `d45` | 🧪 รอผู้ทดสอบ · **เสี่ยงกลาง** (อาจติดข้อจำกัด RAM) | `.CR2` 14/12-bit ไม่แบ่งสไลซ์ · ครอปกลาง 3:2 จาก 4:3 |
| **G12**, **S95** | DIGIC 4 | `d45` | 🧪 รอผู้ทดสอบ · **เสี่ยงสูง** (RAM น้อยและช้าที่สุด) | `.CR2` 12-bit แบบแบ่งสไลซ์ · ครอปกลาง 3:2 จาก 4:3 |
| **G7 X Mark II** | DIGIC 7 | [core](#g7-x-mark-ii-เหลือแต่-m-film-ไม่มีเมนู-chdk) (หรือ `d7`) | 🧪 **รันบนกล้องจริงครั้งแรก 2026-12-23**: โหลดฟิล์ม นับเฟรม และล้างได้ แต่ดับตอนบันทึก (คำสั่งเปลี่ยนชื่อไฟล์ของ Canon) แก้แล้วใน core ซึ่งถ่ายและล้างครบ 8 รูปบนกล้องจริงในวันเดียวกัน อย่าใช้โมดูล `d7` ของ `v0.1.0-alpha.1` กับรุ่นนี้ | `.CR2` 14-bit ไม่แบ่งสไลซ์ · เต็มเฟรม 3:2 |

<sub>ภาพที่ล้างใน v0 จะเป็นสัดส่วน 3:2 เสมอ สำหรับเซนเซอร์ 4:3 ระบบจะครอปส่วนกลาง 3:2 และยังไม่อิงค่าสัดส่วนภาพในเมนูกล้อง (1:1 / 16:9 / 4:3)</sub>

### G7 X Mark II: เหลือแต่ M-Film ไม่มีเมนู CHDK

<p align="center">
  <img src="docs/images/core-g7x2.png" width="100%" alt="M-Film บน G7 X Mark II (ภาพจาก PC) แถวบนแบบ Dial: เลือกฟิล์ม ล้างรูป ดูรูป แถวล่างแบบ Classic: Home ชั้นฟิล์ม ห้องมืด">
</p>

[M-Film core](chdk/core/README.md) ทำให้การ์ดใบนั้นเป็น M-Film อย่างเดียว เปิดกล้องแล้วกด **Wi-Fi** เข้าได้ทันที เป็น M-Film ตัวเดียวกับบน[กล้อง Canon EOS](https://github.com/HNGSeries/mfilm-canon-film-simulation) (0.3.0) ทั้งห้องมืด หน้าดูรูป animation ฟิล์ม 79 ชนิด และ 25 ภาษา แต่หน้าจอทำใหม่ให้เหมาะกับจอเล็ก เลือกได้ 2 แบบ: *Dial* ใช้วงแหวนใหญ่วงเดียวทำทุกอย่าง และ *Classic* หน้าตาเดิมแต่ปุ่มใหญ่ ตอนนี้สั่งด้วยปุ่มและวงแหวน ยังแตะจอไม่ได้ ไม่มีเมนู สคริปต์ หรือโมดูลของ CHDK รูปที่ล้างเป็นขนาด Small (720 x 480) และสีใน LiveView เป็นสีของ Canon บิลด์จากซอร์สด้วย `chdk/build_core.sh` สำหรับเฟิร์มแวร์ 1.01a / 1.01b ยังไม่อยู่ในรุ่นที่ปล่อย วิธีลงและทดสอบ: [docs/G7XMARKII-TEST.md](docs/G7XMARKII-TEST.md)

---

## ฟิล์มทั้ง 8 ชนิด

อยู่ในไฟล์เสริม `mfilm-chdk-0.1.0-alpha.1-films.zip` (ใช้ตารางสีเดียวกับ M-Film EOS `v0.2.5` ดูรายละเอียดใน [scripts/release/LUT-NOTICE.txt](scripts/release/LUT-NOTICE.txt))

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

## ขอบเขตและข้อจำกัด v0

- **ล้างบนกล้องได้เฉพาะขนาด S:** โหมด B ได้ภาพ `720 × 480` ส่วนโหมด C เป็นโหมดสำรองเมื่อ RAM น้อย ได้ภาพ `540 × 360` ขนาด **M** และ **L** จะขึ้นป้าย `IN DEV` และยังเลือกไม่ได้
- **การนับเฟรม:** โมดูล CHDK ทำงานเฉพาะตอนเปิดโหมด `ALT` ดังนั้น v0 จะนับไฟล์ `.CR2` ใหม่เข้าม้วนทุกครั้งที่เปิด M-Film ([docs/chdk-module.md ข้อ 3.1](docs/chdk-module.md#31-frame-counting-review-note-n5)) ยังไม่มีตัวนับสดระหว่างถ่ายนอกโหมด `ALT`
- **ยังไม่มีภาพตัวอย่างหลังล้างบนจอกล้อง:** หน้า S10 จะแสดงชื่อและขนาดไฟล์ JPEG เพื่อประหยัด RAM (เปิดดูภาพบนคอมพิวเตอร์แทน)

---

## สำหรับนักพัฒนา

| หัวข้อ | เอกสารภาษาอังกฤษ |
|---|---|
| การบิลด์โมดูล โครงสร้างการ์ด และหน้าจอเมนู | [docs/chdk-module.md](docs/chdk-module.md) |
| กระบวนการล้างภาพขนาด S เกณฑ์ RAM และผลวัดบน PC | [docs/architecture-s-prototype.md](docs/architecture-s-prototype.md) |
| บันทึกรุ่น v0.1.0-alpha.1 และข้อจำกัดที่ทราบ | [docs/release-notes/v0.1.0-alpha.1.md](docs/release-notes/v0.1.0-alpha.1.md) |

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
- **[Darkrooms](https://github.com/HNGSeries/Darkrooms-app)** — โปรแกรมล้างฟิล์มความละเอียดเต็มบนคอมพิวเตอร์ (การรองรับกล้องคอมแพกต์จะมาหลังรุ่น `app-v0.3.0`)

## สัญญาอนุญาต (License)

เผยแพร่ภายใต้ **GNU General Public License เวอร์ชัน 2 (GPLv2)** เช่นเดียวกับ CHDK ดูรายละเอียดใน [LICENSE](LICENSE)
ตารางสี `LOOK00.LUT`, `LOOK02.LUT` และ `LOOK03.LUT` ดัดแปลงจาก [spektrafilm](https://github.com/andreavolpato/spektrafilm) ภายใต้ **CC BY-SA 4.0** (ดู [scripts/release/LUT-NOTICE.txt](scripts/release/LUT-NOTICE.txt))
