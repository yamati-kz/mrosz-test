#!/usr/bin/env python3
"""
mros-z のメッセージ型の生成 (#msg-types, #10)

.msg から、C++ のヘッダ include/<pkg>/msg/<snake_name>.hpp を生成する。
ヘッダには、構造体、定数、CDR の変換 (mros_z::cdr::Codec)、型名と型ハッシュ (mros_z::Info) が入る。

型ハッシュ (RIHS01_...) は、ROS 2 の型記述（REP-2011）から計算する。
  hash = sha256(json.dumps({"type_description": 自分, "referenced_type_descriptions": 参照先（型名順）}))
  （default 値と定数は含めない。json.dumps は既定の区切りのまま）
  確認済み: std_msgs/msg/String が ROS 2 の値 (RIHS01_df668c74...) と一致する。

.action（interfaces/actions/<pkg>/action/<Name>.action、#17）からは、include/<pkg>/action/<snake_name>.hpp を生成する。
Goal / Result / Feedback の構造体と、SendGoal / GetResult / FeedbackMessage の型名と型ハッシュが入る。

対応する .msg の記法:
  プリミティブ全種（int8〜uint64、float32/64、bool、byte、char、string、wstring）
  string<=N、wstring<=N、T[N]、T[]、T[<=N]、他の型の入れ子（pkg/Name、同じパッケージ内は Name、Header）
  定数（uint8 FOO=1、string BAR="x"）と、プリミティブの既定値
  非対応: wchar（ROS 2 の .msg にもない。エラーで止まる）。string / wstring の既定値と配列の既定値は無視する

使い方:
  tools/mros_z_gen.py                      # interfaces/msgs/ の全型を include/ へ生成する
  tools/mros_z_gen.py --check              # 生成結果が include/ と一致するか確認する（差分があれば 1）
  tools/mros_z_gen.py --only sensor_msgs/msg/Imu --msgs-dir /opt/ros/jazzy/share
                                           # ROS 2 の .msg から、指定した型と、参照先の型だけを生成する
  tools/mros_z_gen.py --only pkg/msg/Foo --msgs-dir my_msgs --out build/gen
                                           # 自作の .msg（<DIR>/<pkg>/msg/<Name>.msg）を別の場所へ生成する
  tools/mros_z_gen.py --verify-ros /opt/ros/jazzy/share
                                           # ROS 2 が入った PC で、ハッシュを ROS 2 の値と比べる
                                           # （--only と組み合わせると、その型だけを比べる）

--msgs-dir は何度でも指定でき、先に書いたものが優先される（interfaces/msgs/ は最後）。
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
    "wstring": (18, "std::u16string"),
}
UNSUPPORTED = ("wchar",)
INT_SUFFIX = {"int64": "LL", "uint64": "ULL"}
NESTED = 1
BOUNDED_STRING = {"string": 21, "wstring": 22}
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

    def __init__(self, pkg, name, text, kind="msg"):
        self.pkg, self.name = pkg, name
        self.text = text
        self.kind = kind  # "msg"、または .srv の Request / Response（"srv"）
        self._fields = None
        self._consts = None

    @property
    def full(self):
        return f"{self.pkg}/{self.kind}/{self.name}"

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
    """(全型の辞書, interfaces/msgs/ にある型の集合)。<DIR>/<pkg>/msg/<Name>.msg を探す。先に書いた DIR が優先"""
    default = os.path.join(ROOT, "interfaces", "msgs")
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


class Srv:
    """.srv（Request と Response を '---' で区切ったもの）。型ハッシュは ROS 2 の Service の記述から計算する"""

    def __init__(self, pkg, name, text, kind="srv"):
        self.pkg, self.name = pkg, name
        self.kind = kind  # "srv"、または .action の SendGoal / GetResult（"action"）
        parts = re.split(r"^---[ \t]*$", text, flags=re.M)
        if len(parts) != 2:
            sys.exit(f"{pkg}/srv/{name}.srv: '---' の行は、ちょうど 1 つ必要です")
        self.request = Msg(pkg, f"{name}_Request", parts[0], kind)
        self.response = Msg(pkg, f"{name}_Response", parts[1], kind)

    @property
    def full(self):
        return f"{self.pkg}/{self.kind}/{self.name}"


def load_srvs(extra_dirs):
    """(全 Service の辞書, interfaces/srvs/ にある Service の集合)。<DIR>/<pkg>/srv/<Name>.srv を探す"""
    default = os.path.join(ROOT, "interfaces", "srvs")
    roots = [os.path.abspath(d) for d in extra_dirs] + [default]
    srvs, local = {}, set()
    for root in roots:
        for path in sorted(glob.glob(os.path.join(root, "*", "srv", "*.srv"))):
            pkg = os.path.basename(os.path.dirname(os.path.dirname(path)))
            name = os.path.basename(path)[:-4]
            key = f"{pkg}/srv/{name}"
            if root == default:
                local.add(key)
            if key in srvs:
                continue
            with open(path, encoding="utf-8") as fp:
                srvs[key] = Srv(pkg, name, fp.read())
    return srvs, local


class Action:
    """.action（Goal、Result、Feedback を '---' で区切ったもの）"""

    def __init__(self, pkg, name, text):
        self.pkg, self.name = pkg, name
        parts = re.split(r"^---[ \t]*$", text, flags=re.M)
        if len(parts) != 3:
            sys.exit(f"{pkg}/action/{name}.action: '---' の行は、ちょうど 2 つ必要です")
        self.goal = Msg(pkg, f"{name}_Goal", parts[0], "action")
        self.result = Msg(pkg, f"{name}_Result", parts[1], "action")
        self.feedback = Msg(pkg, f"{name}_Feedback", parts[2], "action")

    @property
    def full(self):
        return f"{self.pkg}/action/{self.name}"

    @property
    def parts(self):
        return (self.goal, self.result, self.feedback)


def load_actions(extra_dirs):
    """(全 Action の辞書, interfaces/actions/ にある Action の集合)。<DIR>/<pkg>/action/<Name>.action を探す"""
    default = os.path.join(ROOT, "interfaces", "actions")
    roots = [os.path.abspath(d) for d in extra_dirs] + [default]
    actions, local = {}, set()
    for root in roots:
        for path in sorted(glob.glob(os.path.join(root, "*", "action", "*.action"))):
            pkg = os.path.basename(os.path.dirname(os.path.dirname(path)))
            name = os.path.basename(path)[:-len(".action")]
            key = f"{pkg}/action/{name}"
            if root == default:
                local.add(key)
            if key in actions:
                continue
            with open(path, encoding="utf-8") as fp:
                actions[key] = Action(pkg, name, fp.read())
    return actions, local


def normalize(t):
    """'sensor_msgs/Imu' / 'sensor_msgs/msg/Imu' -> 'sensor_msgs/msg/Imu'"""
    p = t.strip("/").split("/")
    if len(p) == 2:
        return f"{p[0]}/msg/{p[1]}"
    if len(p) == 3 and p[1] in ("msg", "srv", "action"):
        return "/".join(p)
    sys.exit(f"型の指定が正しくありません: '{t}'（例: sensor_msgs/msg/Imu、example_interfaces/srv/AddTwoInts）")


def resolve(msgs, owner, base):
    """フィールドの型名 -> 'pkg/msg/Name'（プリミティブなら None）"""
    if base in PRIMITIVES:
        return None
    if base in UNSUPPORTED:
        sys.exit(f"{owner.full}: '{base}' には対応していません")
    if base.count("/") == 2 and base in msgs:
        return base  # .action から作る型の中の 'pkg/action/Name_Goal' など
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
            tid = BOUNDED_STRING[f.base]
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
    if f.default is None or f.base in ("string", "wstring"):
        return "{}"
    if f.array:
        return "{}"
    if f.base == "bool":
        return "{" + cpp_bool(f.default) + "}"
    return "{" + f.default + "}"


def cpp_const(m, c):
    if c.ctype not in PRIMITIVES:
        sys.exit(f"{m.full}: 定数 {c.name} の型 '{c.ctype}' には対応していません")
    if c.ctype in ("string", "wstring"):
        v = c.value
        if len(v) >= 2 and v[0] == v[-1] and v[0] in "\"'":
            v = v[1:-1]
        v = v.replace("\\", "\\\\").replace('"', '\\"')
        if c.ctype == "wstring":
            return f'\tstatic constexpr const char16_t *{c.name} = u"{v}";'
        return f'\tstatic constexpr const char *{c.name} = "{v}";'
    v = c.value
    if c.ctype == "bool":
        v = cpp_bool(v)
    elif c.ctype in INT_SUFFIX:
        v += INT_SUFFIX[c.ctype]
    return f"\tstatic constexpr {PRIMITIVES[c.ctype][1]} {c.name} = {v};"


def include_lines(msgs, ms):
    """標準ヘッダと、入れ子の型のヘッダ（ms は 1 つのヘッダに入れる型のリスト）"""
    uses_array = any(f.array and f.array[0] == "fixed" for m in ms for f in m.fields)
    includes = ['#include <cstdint>', '#include <string>', '#include <vector>']
    if uses_array:
        includes.append('#include <array>')
    includes += ['', '#include "mros_z/cdr.hpp"', '#include "mros_z/message_info.hpp"']
    seen = {}
    for m in ms:
        for f in m.fields:
            nested = resolve(msgs, m, f.base)
            if nested and nested not in seen:
                seen[nested] = True
                p, _, n = nested.split("/")
                includes.append(f'#include "{p}/msg/{snake(n)}.hpp"')
    return includes


def struct_lines(msgs, m, name, indent=""):
    out = [f"{indent}struct {name} {{"]
    for f in m.fields:
        out.append(f"{indent}\t{cpp_type(msgs, m, f)} {f.name}{cpp_default(f)};")
    for c in m.consts:
        out.append(indent + cpp_const(m, c))
    out.append(f"{indent}}};")
    return out


def codec_lines(msgs, m, full_cpp):
    out = ["template <>", f"struct Codec<{full_cpp}, void> {{",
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
    out += ["\t\treturn true;", "\t}", "};"]
    return out


def generate(msgs, m):
    pkg, name = m.pkg, m.name
    guard = f"{pkg}_MSG_{snake(name)}_HPP_".upper()
    full_cpp = f"{pkg}::msg::{name}"
    out = [f"// 自動生成: tools/mros_z_gen.py（interfaces/msgs/{pkg}/msg/{name}.msg）。手で編集しない",
           f"#ifndef {guard}", f"#define {guard}", ""] + include_lines(msgs, [m]) + [
           "", f"namespace {pkg} {{", "namespace msg {", ""]
    out += struct_lines(msgs, m, name)
    out += ["", "} // namespace msg", f"}} // namespace {pkg}", "", "namespace mros_z {", "",
            "template <>", f"struct Info<{full_cpp}> {{",
            f'\tstatic constexpr const char *type_name = "{pkg}::msg::dds_::{name}_";',
            f'\tstatic constexpr const char *type_hash = "{type_hash(msgs, m)}";', "};", "",
            "namespace cdr {", ""]
    out += codec_lines(msgs, m, full_cpp)
    out += ["", "} // namespace cdr", "} // namespace mros_z", "", f"#endif /* {guard} */", ""]
    return "\n".join(out)


# service_msgs/msg/ServiceEventInfo と builtin_interfaces/msg/Time の型記述（Service の型ハッシュに含まれる）
def _field(name, tid, cap=0, nested=""):
    return {"name": name, "type": {"type_id": tid, "capacity": cap, "string_capacity": 0,
                                   "nested_type_name": nested}}


EVENT_INFO_NAME = "service_msgs/msg/ServiceEventInfo"
TIME_DESC = {"type_name": "builtin_interfaces/msg/Time",
             "fields": [_field("sec", PRIMITIVES["int32"][0]), _field("nanosec", PRIMITIVES["uint32"][0])]}
EVENT_INFO_DESC = {"type_name": EVENT_INFO_NAME, "fields": [
    _field("event_type", PRIMITIVES["uint8"][0]),
    _field("stamp", NESTED, 0, "builtin_interfaces/msg/Time"),
    _field("client_gid", PRIMITIVES["uint8"][0] + ARRAY, 16),
    _field("sequence_number", PRIMITIVES["int64"][0])]}


def service_hash(msgs, srv):
    """Service の型ハッシュ。Request / Response / Event（rosidl が足す）を持つ型の記述から計算する"""
    event_name = f"{srv.full}_Event"
    event = {"type_name": event_name, "fields": [
        _field("info", NESTED, 0, EVENT_INFO_NAME),
        _field("request", NESTED + BOUNDED_SEQ, 1, srv.request.full),
        _field("response", NESTED + BOUNDED_SEQ, 1, srv.response.full)]}
    top = {"type_name": srv.full, "fields": [
        _field("request_message", NESTED, 0, srv.request.full),
        _field("response_message", NESTED, 0, srv.response.full),
        _field("event_message", NESTED, 0, event_name)]}
    descs = {d["type_name"]: d for d in (
        TIME_DESC, EVENT_INFO_DESC, event,
        type_description(msgs, srv.request), type_description(msgs, srv.response))}
    seen = {}
    references(msgs, srv.request, seen)
    references(msgs, srv.response, seen)
    for k, v in seen.items():
        descs.setdefault(k, type_description(msgs, v))
    obj = {"type_description": top,
           "referenced_type_descriptions": [descs[k] for k in sorted(descs)]}
    return "RIHS01_" + hashlib.sha256(json.dumps(obj).encode()).hexdigest()


def generate_srv(msgs, srv):
    pkg, name = srv.pkg, srv.name
    guard = f"{pkg}_SRV_{snake(name)}_HPP_".upper()
    full_cpp = f"{pkg}::srv::{name}"
    out = [f"// 自動生成: tools/mros_z_gen.py（interfaces/srvs/{pkg}/srv/{name}.srv）。手で編集しない",
           f"#ifndef {guard}", f"#define {guard}", ""] + include_lines(msgs, [srv.request, srv.response]) + [
           "", f"namespace {pkg} {{", "namespace srv {", "", f"struct {name} {{"]
    out += struct_lines(msgs, srv.request, "Request", "\t")
    out += struct_lines(msgs, srv.response, "Response", "\t")
    out += ["};", "", "} // namespace srv", f"}} // namespace {pkg}", "", "namespace mros_z {", "",
            "template <>", f"struct ServiceInfo<{full_cpp}> {{",
            f'\tstatic constexpr const char *type_name = "{pkg}::srv::dds_::{name}_";',
            f'\tstatic constexpr const char *type_hash = "{service_hash(msgs, srv)}";', "};", "",
            "namespace cdr {", ""]
    out += codec_lines(msgs, srv.request, f"{full_cpp}::Request")
    out += [""]
    out += codec_lines(msgs, srv.response, f"{full_cpp}::Response")
    out += ["", "} // namespace cdr", "} // namespace mros_z", "", f"#endif /* {guard} */", ""]
    return "\n".join(out)


def action_hashes(msgs, act):
    """
    rosidl が .action から作る型（SendGoal、GetResult、FeedbackMessage）の型ハッシュ。
    メンバの構成は、rosidl_parser/definition.py の Action と同じ。
    """
    known = dict(msgs)
    for part in act.parts:
        if not part.fields:
            sys.exit(f"{act.full}: 中身が空の Goal / Result / Feedback には対応していません")
        known[part.full] = part

    uuid = "unique_identifier_msgs/UUID goal_id\n"

    def service(suffix, request, response):
        srv = Srv(act.pkg, f"{act.name}_{suffix}", f"{request}---\n{response}", "action")
        return service_hash(known, srv)

    feedback = Msg(act.pkg, f"{act.name}_FeedbackMessage",
                   uuid + f"{act.feedback.full} feedback\n", "action")
    return {
        "SendGoal": service("SendGoal", uuid + f"{act.goal.full} goal\n",
                            "bool accepted\nbuiltin_interfaces/Time stamp\n"),
        "GetResult": service("GetResult", uuid, f"int8 status\n{act.result.full} result\n"),
        "FeedbackMessage": type_hash(known, feedback),
    }


def generate_action(msgs, act):
    pkg, name = act.pkg, act.name
    guard = f"{pkg}_ACTION_{snake(name)}_HPP_".upper()
    full_cpp = f"{pkg}::action::{name}"
    hashes = action_hashes(msgs, act)
    labels = ("Goal", "Result", "Feedback")
    out = [f"// 自動生成: tools/mros_z_gen.py（interfaces/actions/{pkg}/action/{name}.action）。手で編集しない",
           f"#ifndef {guard}", f"#define {guard}", ""] + include_lines(msgs, list(act.parts)) + [
           "", f"namespace {pkg} {{", "namespace action {", "", f"struct {name} {{"]
    for part, label in zip(act.parts, labels):
        out += struct_lines(msgs, part, label, "\t")
    out += ["};", "", "} // namespace action", f"}} // namespace {pkg}", "", "namespace mros_z {", "",
            "template <>", f"struct ActionInfo<{full_cpp}> {{"]
    for suffix, key in (("SendGoal", "send_goal"), ("GetResult", "get_result"),
                        ("FeedbackMessage", "feedback")):
        out += [f'\tstatic constexpr const char *{key}_type_name = "{pkg}::action::dds_::{name}_{suffix}_";',
                f'\tstatic constexpr const char *{key}_type_hash = "{hashes[suffix]}";']
    out += ["};", "", "namespace cdr {", ""]
    for part, label in zip(act.parts, labels):
        out += codec_lines(msgs, part, f"{full_cpp}::{label}") + [""]
    out += ["} // namespace cdr", "} // namespace mros_z", "", f"#endif /* {guard} */", ""]
    return "\n".join(out)


def verify_ros_action(msgs, targets, share):
    bad = 0
    for full, act in sorted(targets.items()):
        path = os.path.join(share, act.pkg, "action", f"{act.name}.json")
        if not os.path.exists(path):
            print(f"SKIP  {full}: {path} がありません")
            continue
        with open(path, encoding="utf-8") as fp:
            ros = {h["type_name"]: h["hash_string"] for h in json.load(fp)["type_hashes"]}
        for suffix, mine in action_hashes(msgs, act).items():
            theirs = ros.get(f"{full}_{suffix}")
            ok = mine == theirs
            bad += 0 if ok else 1
            print(f"{'OK  ' if ok else 'NG  '}  {full}_{suffix}: {mine}"
                  + ("" if ok else f"  (ROS 2: {theirs})"))
    return bad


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


def verify_ros_srv(msgs, targets, share):
    bad = 0
    for full, srv in sorted(targets.items()):
        mine = service_hash(msgs, srv)
        path = os.path.join(share, srv.pkg, "srv", f"{srv.name}.json")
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
    srvs, srv_local = load_srvs(args.msgs_dir)
    actions, action_local = load_actions(args.msgs_dir)
    only = [normalize(t) for t in args.only]
    if args.only:
        targets = closure(msgs, [t for t in only if "/msg/" in t])
        srv_targets = {}
        for t in only:
            if "/srv/" in t:
                if t not in srvs:
                    sys.exit(f"型 '{t}' の .srv が見つかりません（--msgs-dir で探す場所を足せます）")
                srv_targets[t] = srvs[t]
        action_targets = {}
        for t in only:
            if "/action/" in t:
                if t not in actions:
                    sys.exit(f"型 '{t}' の .action が見つかりません（--msgs-dir で探す場所を足せます）")
                action_targets[t] = actions[t]
        # Service と Action が参照する型も生成する
        used = [p for srv in srv_targets.values() for p in (srv.request, srv.response)]
        used += [p for act in action_targets.values() for p in act.parts]
        for part in used:
            for k, v in closure(msgs, [resolve(msgs, part, f.base) for f in part.fields
                                       if resolve(msgs, part, f.base)]).items():
                targets.setdefault(k, v)
    else:
        targets = {k: msgs[k] for k in sorted(local)}
        srv_targets = {k: srvs[k] for k in sorted(srv_local)}
        action_targets = {k: actions[k] for k in sorted(action_local)}
    if args.verify_ros:
        bad = verify_ros(msgs, targets, args.verify_ros) + verify_ros_srv(msgs, srv_targets, args.verify_ros)
        bad += verify_ros_action(msgs, action_targets, args.verify_ros)
        sys.exit(1 if bad else 0)
    diff = 0
    items = [(m, "msg", m.pkg, m.name, lambda m=m: generate(msgs, m), lambda m=m: type_hash(msgs, m))
             for _, m in sorted(targets.items())]
    items += [(v, "srv", v.pkg, v.name, lambda v=v: generate_srv(msgs, v), lambda v=v: service_hash(msgs, v))
              for _, v in sorted(srv_targets.items())]
    items += [(v, "action", v.pkg, v.name, lambda v=v: generate_action(msgs, v),
               lambda v=v: " ".join(action_hashes(msgs, v).values()))
              for _, v in sorted(action_targets.items())]
    for _, kind, pkg, name, gen, hsh in items:
        path = os.path.join(args.out, pkg, kind, snake(name) + ".hpp")
        text = gen()
        if args.check:
            if not os.path.exists(path) or open(path, encoding="utf-8").read() != text:
                print(f"差分あり: {path}")
                diff += 1
            continue
        os.makedirs(os.path.dirname(path), exist_ok=True)
        open(path, "w", encoding="utf-8").write(text)
        print(f"生成: {os.path.relpath(path)}  {hsh()}")
    sys.exit(1 if diff else 0)


if __name__ == "__main__":
    main()
