# คำสั่ง เครื่องมือ และเรื่องที่ควรรู้

## คำสั่งที่ใช้บ่อย

รันจากโฟลเดอร์ที่ระบุในแต่ละชุด

```zsh
# --- ในโฟลเดอร์หลักของ repo ---
./play-vita.command                        # เล่นพอร์ตบน Vita3K (emulator ของผู้ใช้)
scripts/handover.sh                        # ติดตั้ง build ล่าสุดลง emu/ และคืนค่าเป็นครั้งแรก เติม "port/build/eboot.bin keep" ถ้าจะเก็บเซฟ
wine/play-cd.command                       # เล่นชุด CD ต้นฉบับบน Mac (ใส่อิมเมจแผ่นให้ แล้วถอดตอนปิดเกม)

# --- ใน port/ ---
../tools/venv/bin/python build.py --release -j 8     # คอมไพล์เฉพาะไฟล์ที่เปลี่ยน (ราว 10 วินาที ทั้งหมดราว 3 นาที) ได้ build/sc76.vpk
tests/regen.sh                               # แปลงโค้ดเกมใหม่แล้วคอมไพล์ ผลอยู่ใน tmp/build.out (ใช้หลังแก้ generate_sc76.py)
../scripts/testemu.sh                      # สร้าง emulator สำหรับเทส (emu2 และ emu3) จาก emu/ ต้องทำก่อนใช้สคริปต์เทสข้างล่าง
./play.sh <ชื่อ> 100 < tests/input/rec0s.txt         # รันสคริปต์เทสใน emu2 ภาพอยู่ใน tmp/shots/ log อยู่ใน tmp/<ชื่อ>.log
tests/ab.sh tests/input/rec0s.txt <ชื่อ>              # เทียบโค้ดที่แปลงกับโค้ด NEON ทุกเฟรม ไม่พิมพ์ความต่าง = ตรงกัน
tests/tracks.sh <ชื่อ> 0 2 4 7                # เทียบแบบเดียวกันใน 4 สนาม พร้อมวัดเวลาของเฟรมหนัก (ราว 6 นาที)
../tools/venv/bin/python -I ../scripts/replay.py tmp/<ชื่อ>.snap build/sc76.elf --top 40   # เวลาต่อฟังก์ชันของหนึ่งเฟรม (--translated, --alignment)
tests/easy.sh on                             # ข้อมูลเทสใน emu2: คู่แข่งช้า แข่งรอบเดียว ปลดล็อกครบ (off = คืนค่าเกมจริง)
tests/allsnaps.sh                            # เก็บ snapshot ก่อนโหลดเมนูและ 4 สนาม ด้วย build ล่าสุด (ราว 1 นาที ต้องทำใหม่ทุกครั้งที่คอมไพล์)
tests/lall.sh menu load0 load2 load4 load7   # เล่นการโหลดซ้ำจาก snapshot: เวลา และเทียบหน่วยความจำของเกมกับโค้ดที่แปลง (ราว 1 นาทีต่อชื่อ)

# --- ในโฟลเดอร์หลักของ repo ---
tools/venv/bin/python -I scripts/fn.py analysis/decomp/hotchix2.c 00460470          # โค้ด C ของฟังก์ชัน
tools/venv/bin/python scripts/loadtime.py port/tmp/load0.snap port/build/sc76.elf --data emu2/portable/fs/ux0/data/SuperChix76 --top 60   # เวลาต่อฟังก์ชันของการโหลดทั้งสนาม (--tree 4102c0, --alignment, เมนูใช้ --until 5)
tools/venv/bin/python scripts/x86dis.py original/game/_dir0/HotChix2.exe 0x460470 0x460960   # โค้ดเครื่องของฟังก์ชัน
python3 -I scripts/pe.py original/game/_dir0/HotChix2.exe                   # ดู import/export ของ exe
python3 -I scripts/codemap.py original/game/_dir0/HotChix2.exe analysis/hotchix2_functions.json   # แผนที่โค้ด
```

## เครื่องมือที่ใช้

| เครื่องมือ | รุ่น | อยู่ที่ |
|---|---|---|
| [Vita3K](https://github.com/Vita3K/Vita3K) | 0.2.1 build 4696 (arm64) | `emu/` ข้อมูลอยู่ใน `portable/` ไม่เขียนลง `~/Library/Application Support` ไม่ได้ลงเฟิร์มแวร์ (พอร์ตนี้ไม่ต้องใช้) |
| [VitaSDK](https://github.com/vitasdk/autobuilds) | snapshot 2026-12-16, GCC 15.2.0 | `tools/vitasdk/` |
| [Wine](https://github.com/Gcenx/macOS_Wine_builds) | 11.23 devel (ผ่าน Rosetta) | `wine/` รันผ่าน `run.sh` ซึ่งใช้ sandbox ตาม `game.sb` |
| capstone, unicorn, numpy, Pillow (Python) | จาก pip | `tools/venv/` |
| [Ghidra](https://github.com/NationalSecurityAgency/ghidra) และ JDK | 12.2 และ 25 | **ลบแล้วเพื่อคืนพื้นที่** ผลที่ถอดแล้วอยู่ใน `analysis/decomp/` ถ้าต้องใช้อีกให้รัน `tools/dl/get.sh` แล้ว `tools/decompile.sh` |
| REA (MCP) และ rizin | 7.2.0 และ 0.9.1 (Homebrew มีอยู่แล้ว) | วิเคราะห์โค้ด |
| [libjpeg-turbo](https://github.com/libjpeg-turbo/libjpeg-turbo) | 2.1.5.1 (BSD/IJG) | `port/src/third_party/jpeg/` เฉพาะตัวถอดภาพ ไฟล์ต้นทาง `tools/dl/jpeg/` SHA-256 `61846251941e5791005fb7face196eec24541fce04f12570c308557529e92c75` |
| ตัวแปลงโค้ดและ header ของ UG1VITA | 1.0.2 (MIT) | `port/recompiler/`, `include/` และ `src/lib/` ใน `port/` เพิ่มคำสั่ง MMX 5 ชนิด |
| GitHub CLI (`gh`), `curl`, Python 3, sqlite3 | ของเครื่อง Mac | |

## เรื่องที่ควรรู้

- `HotChix2.exe` เรียกฟังก์ชันวาดภาพตามชื่อที่ `did3d.dll` ส่งออก ค่า `Driver=d3d` ใน `hcgs.ini` น่าจะเป็นตัวเลือกว่าใช้ DLL ไหน ยังไม่ได้ยืนยัน
- Wine 11.23 บน Rosetta ทำให้เกมเด้งตอนเปิดเป็นบางครั้ง เปิด `WINEDEBUG=+seh,+loaddll` ไว้แล้วนิ่งขึ้น (`play-cd.command` ตั้งให้แล้ว) ถ้ายังเด้งให้เปิดใหม่ ห้ามใช้ `+snoop` หรือ `+relay` เพราะเด้งหรือช้ามาก
- `wine/prefix/drive_c/SuperChix-CD` ปิดเพลงไว้ (`MusicStatus=0`) เพราะอิมเมจที่ใส่มีแต่แทร็กข้อมูล และใช้ `d5use.dll` รุ่น พ.ย. 2000 (`D5use.dll.file29`) ที่ build ใกล้กับตัวเกม
- ในชุดติดตั้ง SuperChix มี DLL ชื่อซ้ำต่างแค่ตัวพิมพ์ สคริปต์ `iscab6.py` จึงเติม `.fileNN` ท้ายชื่อไฟล์ที่ซ้ำ
- ซอร์สใน git คือตัวเดียวกับ build 2 ที่อยู่บนเครื่อง (พิสูจน์ 20 ธ.ค. 2026 ด้วยการ clone ใหม่แล้วคอมไพล์) แต่ถ้าคอมไพล์จากศูนย์ hash จะไม่ตรงกับ build 2 เพราะตอนนั้นมี 36 ไฟล์ที่คอมไพล์ไว้ก่อนเพิ่ม flag 2 ตัว และ `d5use` กับ `d5usex` แปลงไว้ก่อนปรับตัวแปลงโค้ด ผลการเล่นเหมือนกัน (เทียบภาพแข่ง 1,248 เฟรม) ตอนนี้ `build.py` คอมไพล์ใหม่เองเมื่อ flag เปลี่ยนแล้ว
