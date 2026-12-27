# SPDX-License-Identifier: GPL-3.0-or-later
"""The IOKit XML parser reads an object written once and referred to after (IDREF)."""
import os
from pathlib import Path
import re
import subprocess
import tempfile
import unittest

SOURCE = (Path(__file__).resolve().parents[2] / "kernel/iokit.cpp").read_text()


def block(start):
    return re.search(r"^" + re.escape(start) + r".*?^};", SOURCE, re.S | re.M).group(0)


PROGRAM = """
#include <cassert>
#include <cerrno>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <vector>
struct DictEntry;
""" + block("struct Value {") + block("struct DictEntry {") + """
const Value* Value::get(const char* key) const {
  for (const auto& kv : dict) if (kv.first == key) return &kv.second;
  return nullptr;
}
""" + block("class XmlParser {") + r"""
bool parse(const std::string& s, Value* v) { return XmlParser(s, false).parse(v); }
int main() {
  // What AXPISystemActionHelper hands IOHIDUserDeviceCreate, as IOCFSerialize writes it.
  Value v;
  assert(parse("<dict ID=\"0\"><key>ReportDescriptor</key><data ID=\"1\">BQwJAQ==</data>"
               "<key>First</key><integer size=\"32\" ID=\"2\">0x7a120</integer>"
               "<key>Second</key><integer IDREF=\"2\"/>"
               "<key>Yes</key><true/></dict>", &v));
  assert(v.get("First")->num == 0x7a120 && v.get("Second")->num == 0x7a120);
  assert(v.get("Second")->t == Value::kNumber && v.get("Yes")->b);
  assert(v.get("ReportDescriptor")->s.size() == 4);
  Value list;
  assert(parse("<array><dict ID=\"4\"><key>a</key><string ID=\"5\">x</string></dict><dict IDREF=\"4\"/>"
               "<string IDREF=\"5\"/></array>", &list));
  assert(list.arr.size() == 3 && list.arr[1].get("a")->s == "x" && list.arr[2].s == "x");
  Value bad;
  assert(!parse("<array><integer/></array>", &bad));
  assert(!parse("<array><integer IDREF=\"9\"/></array>", &bad));
  assert(!parse("<array ID=\"1\"><array IDREF=\"1\"/></array>", &bad));
  std::string bomb = "<array><array ID=\"0\"><true/></array>";
  for (int i = 1; i < 60; ++i) {
    const std::string before = "<array IDREF=\"" + std::to_string(i - 1) + "\"/>";
    bomb += "<array ID=\"" + std::to_string(i) + "\">" + before + before + "</array>";
  }
  assert(!parse(bomb + "</array>", &bad));
}
"""


class XmlReferencesTest(unittest.TestCase):
    def test_references(self):
        with tempfile.TemporaryDirectory() as directory:
            source = Path(directory) / "test.cpp"
            source.write_text(PROGRAM)
            program = Path(directory) / "test"
            subprocess.run([os.environ.get("CXX", "c++"), "-std=c++20", "-Wall", "-Wextra", source, "-o", program], check=True)
            subprocess.run([program], check=True, timeout=30)


if __name__ == "__main__":
    unittest.main()
