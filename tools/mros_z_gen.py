#!/usr/bin/env python3
"""
mros-z のメッセージ型の生成 (#msg-types)

msgs/<pkg>/msg/<Name>.msg から、C++ のヘッダ include/<pkg>/msg/<snake_name>.hpp を生成する。
ヘッダには、構造体、CDR の変換 (mros_z::cdr::Codec)、型名と型ハッシュ (mros_z::Info) が入る。

型ハッシュ (RIHS01_...) は、ROS 2 の型記述（REP-2011）から計算する。
  hash = sha256(json.dumps({"type_description": 自分, "referenced_type_descriptions": 参照先（型名順）}))
  （default 値は含めない。json.dumps は既定の区切りのまま）
  確認済み: std_msgs/msg/String が ROS 2 の値 (RIHS01_df668c74...) と一致する。

使い方:
  tools/mros_z_gen.py                      # msgs/ から include/ へ生成する
  tools/mros_z_gen.py --check              # 生成結果が include/ と一致するか確認する（差分があれば 1）
  tools/mros_z_gen.py --verify-ros /opt/ros/jazzy/share
                                           # ROS 2 が入った PC で、ハッシュを ROS 2 の値と比べる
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
    "float64": (11, "double"), "char": (13, "char"), "bool": (15, "bool"),
    "byte": (16, "uint8_t"), "string": (17, "std::string"),
}
NESTED = 1
ARRAY, BOUNDED_SEQ, UNBOUNDED_SEQ = 48, 96, 144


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
        self.base = base
        self.array = None  # None / ("fixed", n) / ("bounded", n) / ("seq", 0)
        if brackets:
            if bounded:
                self.array = ("bounded", int(size))
            elif size:
                self.array = ("fixed", int(size))
            else:
                self.array = ("seq", 0)


class Msg:
    def __init__(self, pkg, name, text):
        self.pkg, self.name = pkg, name
        self.fields = []
        for line in text.splitlines():
            line = line.split("#", 1)[0].strip()
            if not line:
                continue
            parts = line.split(None, 2)
            if "=" in parts[1] or (len(parts) > 2 and parts[2].startswith("=")):
                continue  # 定数は、ハッシュにも構造体にも含めない
            self.fields.append(Field(parts[0], parts[1], parts[2] if len(parts) > 2 else None))

    @property
    def full(self):
        return f"{self.pkg}/msg/{self.name}"


def load_msgs():
    msgs = {}
    for path in sorted(glob.glob(os.path.join(ROOT, "msgs", "*", "msg", "*.msg"))):
        pkg = path.split(os.sep)[-3]
        name = os.path.basename(path)[:-4]
        msgs[f"{pkg}/msg/{name}"] = Msg(pkg, name, open(path, encoding="utf-8").read())
    return msgs


def resolve(msgs, owner, base):
    """フィールドの型名 -> 'pkg/msg/Name'（プリミティブなら None）"""
    if base in PRIMITIVES:
        return None
    if "/" in base:
        pkg, name = base.split("/", 1)
        full = f"{pkg}/msg/{name}"
    elif base == "Header":
        full = "std_msgs/msg/Header"
    else:
        full = f"{owner.pkg}/msg/{base}"
    if full not in msgs:
        sys.exit(f"{owner.full}: 型 '{base}' の .msg が msgs/ にありません（{full}）")
    return full


def type_description(msgs, m):
    fields = []
    for f in m.fields:
        nested = resolve(msgs, m, f.base)
        tid = NESTED if nested else PRIMITIVES[f.base][0]
        cap = 0
        if f.array:
            kind, cap = f.array
            tid += {"fixed": ARRAY, "bounded": BOUNDED_SEQ, "seq": UNBOUNDED_SEQ}[kind]
        fields.append({"name": f.name, "type": {
            "type_id": tid, "capacity": cap, "string_capacity": 0,
            "nested_type_name": nested or ""}})
    return {"type_name": m.full, "fields": fields}


def references(msgs, m, seen):
    for f in m.fields:
        nested = resolve(msgs, m, f.base)
        if nested and nested not in seen:
            seen[nested] = msgs[nested]
            references(msgs, msgs[nested], seen)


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


def cpp_default(f):
    if f.default is None or f.base == "string":
        return "{}"
    if f.array:
        return "{}"
    return "{" + f.default + "}"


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


def verify_ros(msgs, share):
    bad = 0
    for full, m in sorted(msgs.items()):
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
    ap = argparse.ArgumentParser()
    ap.add_argument("--check", action="store_true")
    ap.add_argument("--verify-ros", metavar="SHARE_DIR")
    args = ap.parse_args()
    msgs = load_msgs()
    if args.verify_ros:
        sys.exit(1 if verify_ros(msgs, args.verify_ros) else 0)
    diff = 0
    for full, m in sorted(msgs.items()):
        path = os.path.join(ROOT, "include", m.pkg, "msg", snake(m.name) + ".hpp")
        text = generate(msgs, m)
        if args.check:
            if not os.path.exists(path) or open(path, encoding="utf-8").read() != text:
                print(f"差分あり: {path}")
                diff += 1
            continue
        os.makedirs(os.path.dirname(path), exist_ok=True)
        open(path, "w", encoding="utf-8").write(text)
        print(f"生成: {os.path.relpath(path, ROOT)}  {type_hash(msgs, m)}")
    sys.exit(1 if diff else 0)


if __name__ == "__main__":
    main()
