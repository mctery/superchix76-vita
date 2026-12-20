# SuperChix '76 บน PS Vita

พอร์ตเกมแข่งรถบน Windows ปี 2000 (Fiendish Games / Small Rockets) ลง PS Vita แบบ native: แปลงโค้ด x86 ของเกมเป็น C++ ล่วงหน้า คอมไพล์เป็น ARM และเขียนตัววาดภาพใหม่ด้วย GXM ไม่มี emulator ตอนเล่น

> **ใช้ส่วนตัวเท่านั้น** repo นี้ต้องเป็น private ใบอนุญาตของเกมห้ามแจกและห้ามทำงานดัดแปลง ตัวติดตั้งในหน้า Releases มีโค้ดที่แปลงจากเกมและภาพของเกมอยู่ ดู [docs/1-game.md](docs/1-game.md)

## สถานะ

เล่นได้บนเครื่องจริงแล้ว (20 ธ.ค. 2026) ไม่มีงานค้าง

| เรื่อง | ผลบนเครื่องจริง |
|---|---|
| เฟรมเรตตอนแข่ง | Amazon เฉลี่ย 47, Amazon กลับทาง 42, Desert 45 fps (เกมจำกัดไว้ที่ 50) |
| โหลดเข้าแข่ง | 2.3 ถึง 3.0 วินาที (เดิมราว 12) |
| กลับเมนู | 1.2 ถึง 1.5 วินาที (เดิม 12.4) |
| ยังไม่ได้วัด | สนาม England, Frisco และ Cop Chase |

## ติดตั้งบน Vita

ต้องมี HENkaku/Enso กับ VitaShell และไฟล์เกมจากแผ่น CD ของตัวเอง ใน repo และในตัวติดตั้งไม่มีไฟล์เกมหรืออิมเมจแผ่น

1. ติดตั้ง `SuperChix76.vpk` จากหน้า Releases ด้วย VitaShell
2. วางไฟล์เกมที่ติดตั้งแล้วจากชุด CD กับอิมเมจแผ่น (`.cue` และ `.bin`) ไว้ที่ `ux0:/data/SuperChix76/` ถ้าไฟล์ขาด เกมจะบอกชื่อไฟล์บนจอ
3. มี [CapUnlocker](https://github.com/GrapheneCt/CapUnlocker) จะดีกว่า เพราะพอร์ตใช้คอร์ที่ 4 ได้

ถ้ามีไฟล์ครบในเครื่อง Mac แล้ว `scripts/to_vita.sh` ส่งให้ผ่าน FTP ของ VitaShell ได้

## คอมไพล์เอง

ต้องมี [VitaSDK](https://vitasdk.org) ที่ `tools/vitasdk/`, Python venv ที่ `tools/venv/` (`pip install -r port/recompiler/requirements.txt capstone unicorn numpy Pillow`) และไฟล์เกมจากชุด CD ที่ `original/game/_dir0/`

```zsh
cd port
for m in d5use d5usex disw8r sc76; do
  ../tools/venv/bin/python generate_sc76.py --module $m --game ../original/game/_dir0 --out generated/$m
done
../tools/venv/bin/python build.py --release -j 8     # ได้ build/sc76.vpk (ราว 3 นาที)
```

ถ้าไม่มีโฟลเดอร์ `livearea/` (ทำจากภาพในเกมด้วย `scripts/livearea.py`) ตัวติดตั้งจะใช้ไอคอนกลางๆ ใน `port/assets/`

## โฟลเดอร์

| โฟลเดอร์ | ของข้างใน | ใน git |
|---|---|---|
| `port/` | ตัวพอร์ต: `src/` โค้ด, `include/`, `recompiler/` ตัวแปลงโค้ด, `shaders/`, `tests/` สคริปต์เทส | ใช่ |
| `port/generated/` `port/build/` `port/tmp/` | โค้ดที่แปลงแล้ว, ไฟล์ที่คอมไพล์, ผลเทส | ไม่ |
| `docs/` | เอกสาร | ใช่ |
| `scripts/` | เครื่องมือวิเคราะห์ วัดความเร็ว และติดตั้ง | ใช่ |
| `analysis/` | แผนที่โค้ด และ log จากเครื่องจริง | บางส่วน |
| `analysis/decomp/` | โค้ดเกมที่ถอดเป็น C | ไม่ |
| `original/` | ของจากผู้ใช้: `archives/` ไฟล์ zip, `image/` อิมเมจ CD, `disc/` ไฟล์ในแผ่น, `game/` ไฟล์เกมที่แตกแล้ว, `rip/` ฉบับขายออนไลน์ | ไม่ |
| `livearea/` | ไอคอนและภาพ LiveArea ที่ทำจากภาพในเกม | ไม่ |
| `releases/` | ตัวที่คอมไพล์แล้ว `build2/` คือตัวที่อยู่บนเครื่องจริงตอนนี้ | ไม่ |
| `emu/` | Vita3K **ของผู้ใช้** อย่าเทสในนี้ ใช้ `scripts/testemu.sh` สร้าง `emu2/` กับ `emu3/` | ไม่ |
| `wine/` | Wine สำหรับรันเกมต้นฉบับ เปิดด้วย `play-cd.command` | แค่สคริปต์ |
| `tools/` | VitaSDK, Python venv, ตัวถอดโค้ด | แค่สคริปต์ |
| `test-app/` | แอปทดสอบ VitaSDK | ใช่ |

เล่นบน Mac: ดับเบิลคลิก `play-vita.command`

## เอกสาร

1. [ตัวเกมและผลวิเคราะห์](docs/1-game.md) รวมเรื่องใบอนุญาต
2. [วิธีที่ใช้พอร์ต](docs/2-port.md) และหน้าที่ของแต่ละไฟล์
3. [การเทสและความเร็ว](docs/3-testing.md)
4. [บนเครื่อง Vita จริง](docs/4-on-the-vita.md) รวมเวลาโหลด
5. [คำสั่ง เครื่องมือ และเรื่องที่ควรรู้](docs/5-commands.md)

## เครดิต

ตัวแปลงโค้ดและรันไทม์มาจาก [UG1VITA](https://github.com/NDRWhun/UG1VITA) ของ NDRWhun (MIT, [ใบอนุญาต](port/LICENSE.ug1vita)) ตัวถอด JPEG คือ [libjpeg-turbo](https://github.com/libjpeg-turbo/libjpeg-turbo) 2.1.5.1 ([ใบอนุญาต](port/src/third_party/jpeg/LICENSE.md)) สร้างด้วย [VitaSDK](https://vitasdk.org) และเทสด้วย [Vita3K](https://vita3k.org)
