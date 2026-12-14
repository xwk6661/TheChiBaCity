"""分析 Content 资源的引用关系，找出未被引用的孤儿资产。"""
import os, re, sys, hashlib, collections

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
CONTENT = os.path.join(ROOT, "Content")
PAT = re.compile(rb"/Game/[A-Za-z0-9_\-/\.]{2,200}")

# 1) 枚举所有包
pkgs = {}   # rel_path -> abspath
for dirpath, _, files in os.walk(CONTENT):
    for f in files:
        if f.lower().endswith((".uasset", ".umap")):
            ap = os.path.join(dirpath, f)
            rel = os.path.relpath(ap, ROOT).replace("\\", "/")
            pkgs[rel] = ap

print(f"[1] Content 包总数: {len(pkgs)}")

# 2) 提取每个包内的字符串引用
def norm(p):
    # /Game/A/B/C.C -> /Game/A/B/C
    s = p.decode("ascii", "ignore").rstrip("/")
    s = s.split(".")[0]
    return s

refs = {}       # rel -> set(normalized game path)
raw_paths = {}  # rel -> set of all matched strings
for rel, ap in pkgs.items():
    try:
        data = open(ap, "rb").read()
    except OSError:
        continue
    found = set()
    for m in PAT.findall(data):
        found.add(norm(m))
    refs[rel] = found

# 3) 建立 package path -> rel 的映射
pkgpath = {}
for rel in pkgs:
    noext = rel[len("Content/"):].rsplit(".", 1)[0]
    pkgpath["/Game/" + noext] = rel
    # 也注册带子对象的形式后面再用 startswith 兜底

# 4) 反向引用统计（谁引用了我）
inbound = collections.defaultdict(set)
external_refs = set()
for rel, targets in refs.items():
    for t in targets:
        if t in pkgpath:
            tgt = pkgpath[t]
            if tgt != rel:
                inbound[tgt].add(rel)
        elif t.startswith("/Game/"):
            external_refs.add(t)

# 5) 孤立节点（无任何入边）
orphans = [r for r in pkgs if not inbound[r]]

# 6) 传给代码/配置的引用（源码里的 /Game/... 路径）
src_refs = set()
for root2, dirs, files in os.walk(ROOT):
    dirs[:] = [d for d in dirs if d not in (".git", "Intermediate", "Binaries", "Saved",
                                            "DerivedDataCache", "node_modules", "Content")]
    for f in files:
        if f.endswith((".cpp", ".h", ".cs", ".ini", ".py", ".md", ".json", ".sud")):
            try:
                txt = open(os.path.join(root2, f), "rb").read().decode("utf-8", "ignore")
            except OSError:
                continue
            for m in re.findall(r"/Game/[A-Za-z0-9_\-/\.]{2,200}", txt):
                src_refs.add(m.rstrip("/").split(".")[0])

def sink(rel):
    noext = rel[len("Content/"):].rsplit(".", 1)[0]
    return "/Game/" + noext

# BFS 从"根"出发：umap + 被代码直接引用的 + 约定入口
roots = set(p for p in pkgs if p.endswith(".umap"))
for p in pkgs:
    if sink(p) in src_refs:
        roots.add(p)

reach = set()
stack = list(roots)
while stack:
    cur = stack.pop()
    if cur in reach:
        continue
    reach.add(cur)
    for t in refs.get(cur, ()):
        if t in pkgpath and pkgpath[t] not in reach:
            stack.append(pkgpath[t])

unreach = [p for p in pkgs if p not in reach]

def size(p):
    try: return os.path.getsize(pkgs[p])
    except OSError: return 0

def group(paths):
    g = collections.Counter()
    c = collections.Counter()
    for p in paths:
        parts = p.split("/")
        key = "/".join(parts[:3]) if len(parts) > 3 else "/".join(parts[:2])
        g[key] += size(p); c[key] += 1
    return g, c

print(f"[2] 根节点(umap/代码引用): {len(roots)}")
for r in sorted(roots):
    print(f"      ROOT {r}")

print(f"\n[3] 可达资产: {len(reach)}   不可达资产: {len(unreach)}")
gu, cu = group(unreach)
print(f"\n[4] 不可达资产按目录汇总 (共 {sum(gu.values())/1024/1024:.1f} MB):")
for k, v in gu.most_common(30):
    print(f"      {v/1024/1024:9.1f} MB  x{cu[k]:<4} {k}")

print("\n[5] 完全无入边(孤儿)资产 by 目录:")
go, co = group(orphans)
for k, v in go.most_common(20):
    print(f"      {v/1024/1024:9.1f} MB  x{co[k]:<4} {k}")

print(f"\n[6] 外部/失效引用 (指向仓库内不存在的包) 共 {len(external_refs)}:")
missing = sorted(t for t in external_refs if t not in pkgpath)
for t in missing[:40]:
    print("      MISSING", t)

print("\n[7] 内容重复检测(按文件大小+哈希):")
sizes = collections.defaultdict(list)
for p in pkgs:
    try: sizes[os.path.getsize(pkgs[p])].append(p)
    except OSError: pass
dups = []
for s, ps in sizes.items():
    if len(ps) < 2: continue
    h = collections.defaultdict(list)
    for p in ps:
        h[hashlib.md5(open(pkgs[p], "rb").read()).hexdigest()].append(p)
    for k, v in h.items():
        if len(v) > 1:
            dups.append(v)
if dups:
    for d in dups:
        print(f"      DUP x{len(d)} ({size(d[0])/1024:.0f} KB):")
        for p in d: print("           ", p)
else:
    print("      未发现字节级重复")

OUT = os.path.join(ROOT, "Saved", "Audit", "unreachable_assets.txt")
os.makedirs(os.path.dirname(OUT), exist_ok=True)
with open(OUT, "w", encoding="utf-8") as fh:
    for p in sorted(unreach, key=lambda x: -size(x)):
        fh.write(f"{size(p):>12}  {p}\n")
print(f"\n[8] 明细已写入 {os.path.relpath(OUT, ROOT)} ({len(unreach)} 条)")
