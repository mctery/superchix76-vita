#!/bin/zsh
# ดับเบิลคลิกเพื่อเล่นพอร์ต PS Vita ของ SuperChix '76 บน Vita3K
cd "${0:A:h}/emu" || exit 1
cat <<'T'
SuperChix '76 บน Vita3K (ปิดหน้าต่างเกมเพื่อออก)

  ปุ่มบนคีย์บอร์ด      บน Vita           ในเมนู                  ตอนแข่ง
  ลูกศร                D-pad             เลื่อนไปปุ่มถัดไป         ซ้าย/ขวา เลี้ยว
  W A S D              สติ๊กซ้าย          เลื่อนไปปุ่มถัดไป         เลี้ยว
  X                    Cross             เลือก                   เร่ง (หรือ E = R)
  Z                    Square            -                       เบรก / ถอย (หรือ Q = L)
  C                    Circle            ย้อนกลับ                 เบรกมือ
  V                    Triangle          -                       เปลี่ยนมุมกล้อง
  Enter                Start             ถัดไป / เริ่มแข่ง          หยุด
  Shift ขวา            Select            -                       แตร

  หน้า Options: ขึ้น/ลง เลือกหัวข้อ  ซ้าย/ขวา เปลี่ยนค่า
  บน Vita แตะปุ่มในเมนูที่จอได้เลย (ใน Vita3K ใช้คลิกแทนการแตะ)

T
exec ./Vita3K.app/Contents/MacOS/Vita3K --frontend sdl -r SCHIX0076 > portable/run.log 2>&1
