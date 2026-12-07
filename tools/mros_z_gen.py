#!/usr/bin/env python3
"""
mros-z のメッセージ型の生成 (#msg-types, #10)

.msg から、C++ のヘッダ include/<pkg>/msg/<snake_name>.hpp を生成する。
ヘッダには、構造体、定数、CDR の変換 (mros_z::cdr::Codec)、型名と型ハッシュ (mros_z::Info) が入る。

型ハッシュ (RIHS01_...) は、ROS 2 の型記述（REP-2011）から計算する。
  hash = sha256(json.dumps({"type_description": 自分, "referenced_type_descriptions": 参照先（型名順）}))
  （default 値と定数は含めない。json.dumps は既定の区切りのまま）
  確認済み: std_msgs/msg/String が ROS 2 の値 (RIHS01_df668c74...) と一致する。

対応する .msg の記法:
  プリミティブ全種（int8〜uint64、float32/64、bool、byte、char、string）
  string<=N、T[N]、T[]、T[<=N]、他の型の入れ子（pkg/Name、同じパッケージ内は Name、Header）
  定数（uint8 FOO=1、string BAR="x"）と、プリミティブの既定値
  非対応: wstring / wchar（エラーで止まる）。string の既定値と配列の既定値は無視する

使い方:
  tools/mros_z_gen.py                      # msgs/ の全型を include/ へ生成する
  tools/mros_z_gen.py --check              # 生成結果が include/ と一致するか確認する（差分があれば 1）
  tools/mros_z_gen.py --only sensor_msgs/msg/Imu --msgs-dir /opt/ros/jazzy/share
                                           # ROS 2 の .msg から、指定した型と、参照先の型だけを生成する
  tools/mros_z_gen.py --only pkg/msg/Foo --msgs-dir my_msgs --out build/gen
                                           # 自作の .msg（<DIR>/<pkg>/msg/<Name>.msg）を別の場所へ生成する
  tools/mros_z_gen.py --verify-ros /opt/ros/jazzy/share
                                           # ROS 2 が入った PC で、ハッシュを ROS 2 の値と比べる
                                           # （--only と組み合わせると、その型だけを比べる）

--msgs-dir は何度でも指定でき、先に書いたものが優先される（msgs/ は最後）。
--msgs-dir を使うときは、--only で生成する型を指定する（ROS 2 全体を生成しないため）。
"""
import argparse
import glob
import hashlib
import json
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

# (ROS の型名) -> (type_id, C++ の型)
PRIMITIVES = {
    "int8": (2, "int8_t"), "uint8": (3, "uint8_t"), "int16": (4, "int16_t"),
    "uint16": (5, "uint16_t"), "int32": (6, "int32_t"), "uint32": (7, "uint32_t"),
    "int64": (8, "int64_t"), "uint64": (9, "uint64_t"), "float32": (10, "float"),
    "float64": (11, "double"), "char": (13, "uint8_t"), "bool": (15, "bool"),
    "byte": (16, "uint8_t"), "string": (17, "std::string"),
}
UNSUPPORTED = ("wstring", "wchar")
INT_SUFFIX = {"int64": "LL", "uint64": "ULL"}
NESTED = 1
BOUNDED_STRING = 21
ARRAY, BOUNDED_SEQ, UNBOUNDED_SEQ = 48, 96, 144

CONST_RE = re.compile(r"^\s*(\S+)\s+(\w+)\s*=\s*(.*?)\s*$")


def snake(name):
    """rosidl と同じ変換（UInt16 -> u_int16）"""
    name = re.sub("(.)([A-Z][a-z]+)", r"\1_\2", name)
    name = re.sub("([a-z0-9])([A-Z])", r"\1_\2", name)
    return name.lower()


class Field:
    def __init__(self, ftype, name, default):
        self.name = name
        self.default = default
        m = re.fullmatch(r"(.+?)(\[(<=)?(\d*)\])?", ftype)
        base, brackets, bounded, size = m.group(1), m.group(2), m.group(3), m.group(4)
        self.string_cap = 0  # string<=N の N（0 なら上限なし）
        b = re.fullmatch(r"(w?string)<=(\d+)", base)
        if b:
            base, self.string_cap = b.group(1), int(b.group(2))
        self.base = base
        self.array = None  # None / ("fixed", n) / ("bounded", n) / ("seq", 0)
        if brackets:
            if bounded:
                self.array = ("bounded", int(size))
            elif size:
                self.array = ("fixed", int(size))
            else:
                self.array = ("seq", 0)


class Const:
    def __init__(self, ctype, name, value):
        self.ctype, self.name, self.value = ctype, name, value


class Msg:
    """.msg の解釈は、使うときまで行わない（ROS 2 の share を指定しても、無関係な型で止まらない）"""

    def __init__(self, pkg, name, text):
        self.pkg, self.name = pkg, name
        self.text = text
        self._fields = None
        self._consts = None

    @property
    def full(self):
        return f"{self.pkg}/msg/{self.name}"

    @property
    def fields(self):
        self._parse()
        return self._fields

    @property
    def consts(self):
        self._parse()
        return self._consts

    def _parse(self):
        if self._fields is not None:
            return
        fields, consts = [], []
        for lineno, line in enumerate(self.text.splitlines(), 1):
            stripped = line.split("#", 1)[0].strip()
            if not stripped:
                continue
            head = stripped.split(None, 1)[0]
            # string の定数は、行末までが値（# も値の一部）
            is_string = head in ("string", "wstring") or head.startswith(("string<=", "wstring<="))
            c = CONST_RE.match(line if is_string else stripped)
            if c:
                value = c.group(3)
                if not is_string:
                    value = value.split("#", 1)[0].strip()
                consts.append(Const(c.group(1), c.group(2), value))
                continue
            parts = stripped.split(None, 2)
            if len(parts) < 2:
                sys.exit(f"{self.full}:{lineno}: 解釈できない行です: {line!r}")
            fields.append(Field(parts[0], parts[1], parts[2] if len(parts) > 2 else None))
        self._fields, self._consts = fields, consts


def load_msgs(extra_dirs):
    """(全型の辞書, msgs/ にある型の集合)。<DIR>/<pkg>/msg/<Name>.msg を探す。先に書いた DIR が優先"""
    default = os.path.join(ROOT, "msgs")
    roots = [os.path.abspath(d) for d in extra_dirs] + [default]
    msgs, local = {}, set()
    for root in roots:
        for path in sorted(glob.glob(os.path.join(root, "*", "msg", "*.msg"))):
            pkg = os.path.basename(os.path.dirname(os.path.dirname(path)))
            name = os.path.basename(path)[:-4]
            key = f"{pkg}/msg/{name}"
            if root == default:
                local.add(key)
            if key in msgs:
                continue
            with open(path, encoding="utf-8") as fp:
                msgs[key] = Msg(pkg, name, fp.read())
    return msgs, local


def normalize(t):
    """'sensor_msgs/Imu' / 'sensor_msgs/msg/Imu' -> 'sensor_msgs/msg/Imu'"""
    p = t.strip("/").split("/")
    if len(p) == 2:
        return f"{p[0]}/msg/{p[1]}"
    if len(p) == 3 and p[1] == "msg":
        return "/".join(p)
    sys.exit(f"型の指定が正しくありません: '{t}'（例: sensor_msgs/msg/Imu）")


def resolve(msgs, owner, base):
    """フィールドの型名 -> 'pkg/msg/Name'（プリミティブなら None）"""
    if base in PRIMITIVES:
        return None
    if base in UNSUPPORTED:
        sys.exit(f"{owner.full}: '{base}' には対応していません")
    if "/" in base:
        pkg, name = base.split("/", 1)
        full = f"{pkg}/msg/{name}"
    elif base == "Header":
        full = "std_msgs/msg/Header"
    else:
        full = f"{owner.pkg}/msg/{base}"
    if full not in msgs:
        sys.exit(f"{owner.full}: 型 '{base}' の .msg が見つかりません（{full}。--msgs-dir で探す場所を足せます）")
    return full


def type_description(msgs, m):
    fields = []
    for f in m.fields:
        nested = resolve(msgs, m, f.base)
        tid = NESTED if nested else PRIMITIVES[f.base][0]
        if f.string_cap:
            tid = BOUNDED_STRING
        cap = 0
        if f.array:
            kind, cap = f.array
            tid += {"fixed": ARRAY, "bounded": BOUNDED_SEQ, "seq": UNBOUNDED_SEQ}[kind]
        fields.append({"name": f.name, "type": {
            "type_id": tid, "capacity": cap, "string_capacity": f.string_cap,
            "nested_type_name": nested or ""}})
    return {"type_name": m.full, "fields": fields}


def references(msgs, m, seen):
    for f in m.fields:
        nested = resolve(msgs, m, f.base)
        if nested and nested not in seen:
            seen[nested] = msgs[nested]
            references(msgs, msgs[nested], seen)


def closure(msgs, keys):
    """指定した型と、それが（入れ子で）参照する型"""
    seen = {}
    for k in keys:
        if k not in msgs:
            sys.exit(f"型 '{k}' の .msg が見つかりません（--msgs-dir で探す場所を足せます）")
        seen[k] = msgs[k]
    for k in list(seen):
        references(msgs, seen[k], seen)
    return seen


def type_hash(msgs, m):
    seen = {}
    references(msgs, m, seen)
    obj = {"type_description": type_description(msgs, m),
           "referenced_type_descriptions": [type_description(msgs, seen[k]) for k in sorted(seen)]}
    return "RIHS01_" + hashlib.sha256(json.dumps(obj).encode()).hexdigest()


def cpp_type(msgs, m, f):
    nested = resolve(msgs, m, f.base)
    if nested:
        pkg, _, name = nested.split("/")
        base = f"{pkg}::msg::{name}"
    else:
        base = PRIMITIVES[f.base][1]
    if f.array and f.array[0] in ("seq", "bounded"):
        return f"std::vector<{base}>"
    if f.array:
        return f"std::array<{base}, {f.array[1]}>"
    return base


def cpp_bool(v):
    return "true" if v.strip().lower() in ("true", "1") else "false"


def cpp_default(f):
    if f.default is None or f.base == "string":
        return "{}"
    if f.array:
        return "{}"
    if f.base == "bool":
        return "{" + cpp_bool(f.default) + "}"
    return "{" + f.default + "}"


def cpp_const(m, c):
    if c.ctype not in PRIMITIVES:
        sys.exit(f"{m.full}: 定数 {c.name} の型 '{c.ctype}' には対応していません")
    if c.ctype == "string":
        v = c.value
        if len(v) >= 2 and v[0] == v[-1] and v[0] in "\"'":
            v = v[1:-1]
        v = v.replace("\\", "\\\\").replace('"', '\\"')
        return f'\tstatic constexpr const char *{c.name} = "{v}";'
    v = c.value
    if c.ctype == "bool":
        v = cpp_bool(v)
    elif c.ctype in INT_SUFFIX:
        v += INT_SUFFIX[c.ctype]
    return f"\tstatic constexpr {PRIMITIVES[c.ctype][1]} {c.name} = {v};"


def generate(msgs, m):
    pkg, name = m.pkg, m.name
    guard = f"{pkg}_MSG_{snake(name)}_HPP_".upper()
    uses_array = any(f.array and f.array[0] == "fixed" for f in m.fields)
    includes = ['#include <cstdint>', '#include <string>', '#include <vector>']
    if uses_array:
        includes.append('#include <array>')
    includes += ['', '#include "mros_z/cdr.hpp"', '#include "mros_z/message_info.hpp"']
    seen = {}
    for f in m.fields:
        nested = resolve(msgs, m, f.base)
        if nested and nested not in seen:
            seen[nested] = True
            p, _, n = nested.split("/")
            includes.append(f'#include "{p}/msg/{snake(n)}.hpp"')
    full_cpp = f"{pkg}::msg::{name}"
    out = [f"// 自動生成: tools/mros_z_gen.py（msgs/{pkg}/msg/{name}.msg）。手で編集しない",
           f"#ifndef {guard}", f"#define {guard}", ""] + includes + ["", f"namespace {pkg} {{", "namespace msg {", ""]
    out.append(f"struct {name} {{")
    for f in m.fields:
        out.append(f"\t{cpp_type(msgs, m, f)} {f.name}{cpp_default(f)};")
    for c in m.consts:
        out.append(cpp_const(m, c))
    out += ["};", "", "} // namespace msg", f"}} // namespace {pkg}", "", "namespace mros_z {", "",
            "template <>", f"struct Info<{full_cpp}> {{",
            f'\tstatic constexpr const char *type_name = "{pkg}::msg::dds_::{name}_";',
            f'\tstatic constexpr const char *type_hash = "{type_hash(msgs, m)}";', "};", "",
            "namespace cdr {", "", "template <>", f"struct Codec<{full_cpp}, void> {{",
            f"\tstatic void write(Writer &w, const {full_cpp} &m)", "\t{"]
    if not m.fields:
        out.append("\t\t(void)w;\n\t\t(void)m;")
    for f in m.fields:
        t = cpp_type(msgs, m, f)
        if f.array and f.array[0] == "fixed":
            out.append(f"\t\tfor (const auto &e : m.{f.name}) {{\n\t\t\tCodec<std::decay_t<decltype(e)>>::write(w, e);\n\t\t}}")
        else:
            out.append(f"\t\tCodec<{t}>::write(w, m.{f.name});")
    out += ["\t}", "", f"\tstatic bool read(Reader &r, {full_cpp} &m)", "\t{"]
    if not m.fields:
        out.append("\t\t(void)r;\n\t\t(void)m;")
    for f in m.fields:
        t = cpp_type(msgs, m, f)
        if f.array and f.array[0] == "fixed":
            out.append(f"\t\tfor (auto &e : m.{f.name}) {{\n\t\t\tif (!Codec<std::decay_t<decltype(e)>>::read(r, e)) {{\n\t\t\t\treturn false;\n\t\t\t}}\n\t\t}}")
        else:
            out.append(f"\t\tif (!Codec<{t}>::read(r, m.{f.name})) {{\n\t\t\treturn false;\n\t\t}}")
    out += ["\t\treturn true;", "\t}", "};", "", "} // namespace cdr", "} // namespace mros_z", "",
            f"#endif /* {guard} */", ""]
    return "\n".join(out)


def verify_ros(msgs, targets, share):
    bad = 0
    for full, m in sorted(targets.items()):
        mine = type_hash(msgs, m)
        path = os.path.join(share, m.pkg, "msg", f"{m.name}.json")
        if not os.path.exists(path):
            print(f"SKIP  {full}: {path} がありません")
            continue
        found = re.findall(r"RIHS01_[0-9a-f]{64}", open(path, encoding="utf-8").read())
        ok = mine in found
        bad += 0 if ok else 1
        print(f"{'OK  ' if ok else 'NG  '}  {full}: {mine}" + ("" if ok else f"  (ROS 2: {found})"))
    return bad


def main():
    ap = argparse.ArgumentParser(description="mros-z のメッセージ型の生成")
    ap.add_argument("--check", action="store_true", help="生成結果が出力先と一致するか確認する")
    ap.add_argument("--verify-ros", metavar="SHARE_DIR", help="型ハッシュを ROS 2 の値と比べる")
    ap.add_argument("--msgs-dir", action="append", default=[], metavar="DIR",
                    help="<DIR>/<pkg>/msg/<Name>.msg を探す場所を足す（何度でも指定できる）")
    ap.add_argument("--only", nargs="+", action="extend", default=[], metavar="TYPE",
                    help="生成する型（例: sensor_msgs/msg/Imu）。参照先の型も生成する")
    ap.add_argument("--out", default=os.path.join(ROOT, "include"), metavar="DIR",
                    help="ヘッダの出力先（既定: include/）")
    args = ap.parse_args()
    if args.msgs_dir and not args.only:
        ap.error("--msgs-dir を使うときは、--only で生成する型を指定してください")
    msgs, local = load_msgs(args.msgs_dir)
    if args.only:
        targets = closure(msgs, [normalize(t) for t in args.only])
    else:
        targets = {k: msgs[k] for k in sorted(local)}
    if args.verify_ros:
        sys.exit(1 if verify_ros(msgs, targets, args.verify_ros) else 0)
    diff = 0
    for full, m in sorted(targets.items()):
        path = os.path.join(args.out, m.pkg, "msg", snake(m.name) + ".hpp")
        text = generate(msgs, m)
        if args.check:
            if not os.path.exists(path) or open(path, encoding="utf-8").read() != text:
                print(f"差分あり: {path}")
                diff += 1
            continue
        os.makedirs(os.path.dirname(path), exist_ok=True)
        open(path, "w", encoding="utf-8").write(text)
        print(f"生成: {os.path.relpath(path)}  {type_hash(msgs, m)}")
    sys.exit(1 if diff else 0)


if __name__ == "__main__":
    main()
