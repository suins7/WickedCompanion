# 把小地图数据打包成 src/wickedmap/wickedmap.pak（LZMS 压缩，Windows 自带的压缩接口）。
# 用法: python pack_wickedmap.py <数据目录> <解开 brotli 的 path.bin/path.wid 所在目录> <输出>
import ctypes, json, os, struct, sys
data, raw, out = sys.argv[1:4]; cab = ctypes.WinDLL("cabinet")
def lzms(b):
    h = ctypes.c_void_p(); assert cab.CreateCompressor(5, None, ctypes.byref(h)); n = ctypes.c_size_t(); buf = ctypes.create_string_buffer(len(b) + 65536)
    ok = cab.Compress(h, b, ctypes.c_size_t(len(b)), buf, ctypes.c_size_t(len(buf)), ctypes.byref(n)); cab.CloseCompressor(h); assert ok; return buf.raw[: n.value]
items = []
for f in ["points.json", "loot.json", "targets.json", "quests.json", "gates.json", "maps/regions.json"]:
    items.append((f, json.dumps(json.load(open(os.path.join(data, f), encoding="utf-8")), ensure_ascii=False, separators=(",", ":")).encode()))
for f in ["path.bin", "path.wid"]: items.append((f, open(os.path.join(raw, f), "rb").read()))
for f in sorted(os.listdir(os.path.join(data, "maps"))):
    if f.endswith(".png"): items.append(("maps/" + f, open(os.path.join(data, "maps", f), "rb").read()))
head = 8 + sum(16 + len(n.encode()) for n, _ in items); idx = b"WMP1" + struct.pack("<I", len(items)); body = b""
for n, b in items:
    c = b if n.endswith(".png") else lzms(b); c = c if len(c) < len(b) else b; k = n.encode(); idx += struct.pack("<I", len(k)) + k + struct.pack("<III", len(b), len(c), head + len(body)); body += c; print(n, len(b), len(c)) if not n.endswith(".png") else None
open(out, "wb").write(idx + body); print("total", len(idx + body))
