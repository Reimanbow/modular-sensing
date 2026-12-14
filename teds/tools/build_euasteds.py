"""Build the incompatible v2 sensor-script EUAS-TEDS format.

EUAS-TEDS alone uses two-byte big-endian tuple lengths. Scripts must name
their register/buffer operands and contain an explicit END instruction.
"""
import argparse
import struct
import re
from teds_common import finalize_teds, TEDS_EUA

OP={"load":0x00,"mov":0x01,"and":0x02,"or":0x03,"xor":0x04,"not":0x05,
    "shl":0x06,"shr":0x07,"bswap":0x08,"write":0x20,"read":0x21,
    "write_read":0x22,"verify":0x40,"wait":0x60,"delay_ms":0x60,
    "poll":0x61,"end":0xff}
ENTRY={"init":0x01,"operate":0x02,"idle":0x03,"config":0x10,
       "read":0x20,"reset":0xff}
SELECTOR={"r0":0,"r1":1,"r2":2,"r3":3,"buffer":4,"none":5}
VERIFY_ALG={"crc":0,"sum":1,"xor":2,"fletcher":3}
POLL_COND={"mask_eq":0,"greater_equal":1,"ack":2}

def integer(v): return v if isinstance(v,int) else int(str(v),0)
def data_bytes(v):
    if isinstance(v,(bytes,bytearray)): return bytes(v)
    if isinstance(v,list): return bytes(integer(x) for x in v)
    return bytes(int(x,16) for x in str(v).split())
def selector(v):
    try:return SELECTOR[str(v).lower()]
    except KeyError as e:raise ValueError(f"invalid operand selector: {v}") from e
def u16(v):
    v=integer(v)
    if not 0<=v<=0xffff:raise ValueError(f"value does not fit uint16: {v}")
    return struct.pack(">H",v)
def u64(v):
    v=integer(v)
    if not 0<=v<=0xffffffffffffffff:raise ValueError(f"value does not fit uint64: {v}")
    return struct.pack(">Q",v)
def tlv2(t,value):
    if len(value)>0xffff:raise ValueError(f"TLV value too long: {len(value)}")
    return bytes([t])+u16(len(value))+value

def encode_i2c(step,poll=False):
    op=step["op"]
    addr=integer(step["addr"])
    if not 0<=addr<=0x7f:raise ValueError(f"invalid 7-bit I2C address: {addr}")
    if op=="write":
        d=data_bytes(step.get("data",b""));return bytes([OP[op],addr])+u16(len(d))+d
    prefix=bytes([OP[op]])+(b"" if poll else bytes([selector(step["out"])]))+bytes([addr])
    if op=="read":return prefix+u16(step["len"])
    if op=="write_read":
        d=data_bytes(step.get("data",b""));return prefix+u16(len(d))+d+u16(step["len"])
    raise ValueError(f"POLL contains non-I2C operation: {op}")

def encode_verify(step):
    alg=VERIFY_ALG[str(step["algorithm"]).lower()];flags=integer(step.get("flags",0))
    head=bytes([OP["verify"],selector(step["src"]),alg])+u16(step["data_len"])
    head+=bytes([integer(step["check_len"]),flags,integer(step["width"])])
    if alg==0:return head+u64(step["polynomial"])+u64(step.get("initial",0))+u64(step.get("xorout",0))
    if alg in (1,2):return head+u64(step.get("initial",0))
    return head+u64(step.get("initial1",0))+u64(step.get("initial2",0))

def encode_poll(step):
    cond=POLL_COND[str(step["condition"]).lower()]
    out=bytes([OP["poll"],cond])+u16(step["interval_ms"])+u16(step["timeout_ms"])
    if cond==0:out+=u64(step["mask"])+u64(step["expected"])
    elif cond==1:out+=u64(step["expected"])
    return out+encode_i2c(step["i2c"],True)

def encode_script(steps,output_bytes=None):
    if output_bytes is not None:raise ValueError("output_bytes is obsolete; add an explicit 'end' step")
    out=b""
    for step in steps:
        op=str(step["op"]).lower()
        if op in ("write","read","write_read"):out+=encode_i2c(step)
        elif op=="load":out+=bytes([OP[op],selector(step["reg"])])+u64(step["value"])
        elif op in ("mov","and","or","xor","not"):out+=bytes([OP[op],selector(step["dst"]),selector(step["src"])])
        elif op in ("shl","shr"):out+=bytes([OP[op],selector(step["dst"]),integer(step["count"])])
        elif op=="bswap":out+=bytes([OP[op],selector(step["dst"]),integer(step["n"])])
        elif op in ("wait","delay_ms"):out+=bytes([OP[op]])+u16(step["ms"])
        elif op=="verify":out+=encode_verify(step)
        elif op=="poll":out+=encode_poll(step)
        elif op=="end":out+=bytes([OP[op],selector(step["src"])])
        else:raise ValueError(f"unknown operation: {op}")
    if len(out)<2 or out[-2]!=OP["end"]:raise ValueError("every script must end with an explicit END")
    return out

def build(cfg):
    scripts=cfg.get("scripts",{});payload=b""
    if "output_bytes" in scripts:raise ValueError("scripts.output_bytes is obsolete")
    for name,entry in ENTRY.items():
        if name in scripts:payload+=tlv2(entry,encode_script(scripts[name]))
    # TEDS-ID value: family, sub-family, class, version, tuple_length=2.
    tedsid=tlv2(3,bytes([0,0xff,TEDS_EUA,2,2]))
    return finalize_teds(tedsid+(tlv2(10,payload) if payload else b""))

def parse_assembly(source):
    """Parse ENTRY: blocks and positional instructions into the existing encoder input."""
    scripts = {}
    current = None
    for line_number, raw in enumerate(source.splitlines(), 1):
        line = raw.split('#', 1)[0].strip()
        if not line:
            continue
        try:
            if line.endswith(':'):
                name = line[:-1].strip().lower()
                if name not in ENTRY or name in scripts:
                    raise ValueError(f"unknown or duplicate entry: {name}")
                current = scripts[name] = []
                continue
            if current is None:
                raise ValueError("instruction outside entry")
            parts = [p for p in re.split(r'[\s,]+', line) if p]
            op, args = parts[0].lower(), parts[1:]
            op = {'shift_l':'shl', 'shift_r':'shr'}.get(op, op)
            if op not in OP:
                raise ValueError(f"unknown operation: {op}")
            if op == 'delay_ms': op = 'wait'
            fields = {
                'load': ('reg','value'), 'mov': ('dst','src'),
                'and': ('dst','src'), 'or': ('dst','src'),
                'xor': ('dst','src'), 'not': ('dst','src'),
                'shl': ('dst','count'), 'shr': ('dst','count'),
                'bswap': ('dst','n'), 'read': ('out','addr','len'),
                'write_read': ('out','addr','data','len'),
                'wait': ('ms',), 'end': ('src',),
                'verify': ('src','algorithm','data_len','check_len','flags','width',
                           'polynomial','initial','xorout'),
                'poll': ('condition','interval_ms','timeout_ms','mask','expected',
                         'i2c_op','addr','data','len'),
            }
            if op == 'write':
                if not args: raise ValueError('WRITE requires an address')
                step = {'op':op,'addr':args[0],'data':args[1:]}
            elif op == 'poll':
                cond = args[0].lower() if args else ''
                head = {'mask_eq':5,'greater_equal':4,'ack':3}.get(cond)
                if head is None or len(args) < head+2:
                    raise ValueError('invalid POLL operands')
                keys = ('condition','interval_ms','timeout_ms') + (
                    ('mask','expected') if cond == 'mask_eq' else
                    ('expected',) if cond == 'greater_equal' else ())
                step = dict(zip(keys,args[:head])); step['op'] = op
                io = args[head].lower()
                tail = args[head+1:]
                if io == 'read' and len(tail) == 2:
                    step['i2c'] = dict(op=io,addr=tail[0],len=tail[1])
                elif io == 'write_read' and len(tail) >= 3:
                    step['i2c'] = dict(op=io,addr=tail[0],data=tail[1:-1],len=tail[-1])
                else: raise ValueError('invalid POLL I2C instruction')
            elif op == 'verify':
                alg = args[1].lower() if len(args)>1 else ''
                keys = fields[op] if alg == 'crc' else (
                    ('src','algorithm','data_len','check_len','flags','width','initial')
                    if alg in ('sum','xor') else
                    ('src','algorithm','data_len','check_len','flags','width','initial1','initial2'))
                if len(args) != len(keys): raise ValueError('invalid VERIFY operand count')
                step = dict(zip(keys,args)); step['op'] = op
            elif op == 'write_read':
                if len(args)<4: raise ValueError('invalid WRITE_READ operands')
                step = dict(op=op,out=args[0],addr=args[1],data=args[2:-1],len=args[-1])
            else:
                keys = fields[op]
                if len(args) != len(keys): raise ValueError(f'{op.upper()} requires {len(keys)} operands')
                step = dict(zip(keys,args));step['op']=op
            current.append(step)
        except (ValueError, KeyError, IndexError) as exc:
            raise ValueError(f'line {line_number}: {exc}') from exc
    return {'scripts':scripts}

def build_assembly(source):
    return build(parse_assembly(source))

def main():
    p=argparse.ArgumentParser();p.add_argument("assembly_file");p.add_argument("-o","--output",default="euasteds.bin")
    a=p.parse_args()
    with open(a.assembly_file,encoding="utf-8") as f:binary=build_assembly(f.read())
    with open(a.output,"wb") as f:f.write(binary)
    print(f"EUASTEDS: {len(binary)} bytes -> {a.output}")

if __name__=="__main__":main()
