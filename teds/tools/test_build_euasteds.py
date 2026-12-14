import struct
from pathlib import Path

import build_euasteds as b

def test_script():
    steps=[
        {"op":"write","addr":0x44,"data":"24 00"},
        {"op":"wait","ms":15},
        {"op":"read","out":"buffer","addr":0x44,"len":6},
        {"op":"verify","src":"buffer","algorithm":"crc","data_len":2,
         "check_len":1,"flags":0,"width":8,"polynomial":0x31,"initial":0xff,"xorout":0},
        {"op":"end","src":"buffer"}]
    encoded=b.encode_script(steps)
    assert encoded[:6]==bytes([0x20,0x44,0,2,0x24,0])
    assert encoded[6:9]==bytes([0x60,0,15])
    assert encoded[9:14]==bytes([0x21,4,0x44,0,6])
    assert encoded[-2:]==bytes([0xff,4])

def test_poll_and_bitops():
    steps=[{"op":"load","reg":"r0","value":0xff},{"op":"not","dst":"r1","src":"r0"},
      {"op":"poll","condition":"mask_eq","mask":1,"expected":1,"interval_ms":2,"timeout_ms":10,
       "i2c":{"op":"write_read","addr":0x48,"data":"00","len":2}},
      {"op":"end","src":"r1"}]
    encoded=b.encode_script(steps)
    assert encoded[0]==0 and encoded[10:13]==bytes([5,1,0])
    assert 0x61 in encoded and encoded[-2:]==bytes([0xff,1])

def test_teds():
    t=b.build({"scripts":{"init":[{"op":"end","src":"none"}],
                            "read":[{"op":"read","out":"buffer","addr":0x44,"len":2},
                                    {"op":"end","src":"buffer"}]}})
    assert struct.unpack(">I",t[:4])[0]==len(t)-4
    assert t[4:12]==bytes([3,0,5,0,0xff,7,2,2])
    assert t[12:15]==bytes([10,0,15])
    assert ((sum(t[:-2])+struct.unpack(">H",t[-2:])[0])&0xffff)==0xffff

def test_reject_old_format():
    try:b.encode_script([{"op":"read","addr":0x44,"len":2}],2)
    except ValueError:return
    raise AssertionError("legacy output_bytes accepted")

def test_assembly_operands():
    source = """INIT:
    WRITE 0x44, 0x24, 0x00 # command
    END NONE
READ:
    POLL MASK_EQ, 2, 10, 1, 1, WRITE_READ, 0x48, 0x00, 2
    SHIFT_R R0, 8
    END R0
"""
    cfg = b.parse_assembly(source)
    assert b.encode_script(cfg['scripts']['init']) == bytes([0x20,0x44,0,2,0x24,0,0xff,5])
    assert b.build_assembly(source) == b.build(cfg)
    for invalid in ("READ:\n    READ R0, 0x44\n    END R0", "READ:\n    END R0\nREAD:\n    END R0"):
        try: b.build_assembly(invalid)
        except ValueError: pass
        else: raise AssertionError('invalid assembly accepted')

def test_sensor_assemblies():
    root=Path(__file__).resolve().parent.parent / "sensors"
    paths=sorted(root.glob("*/euasteds_ch*.asm"))
    assert paths
    for path in paths:
        with path.open(encoding="utf-8") as f:
            image=b.build_assembly(f.read())
        assert len(image)<=4096, path

if __name__=="__main__":
    test_script();test_poll_and_bitops();test_teds();test_reject_old_format();test_assembly_operands()
    test_sensor_assemblies()
    print("build_euasteds: OK")
