"""Check the native interface dictionaries without a ROM or an SDL build."""

import ast
from pathlib import Path
import re
import textwrap
import unittest


NATIVE = Path(__file__).resolve().parents[1]
STRING = r'"(?:\\.|[^"\\])*"'
PAIR = re.compile(r"\{\s*(" + STRING + r")\s*,\s*(" + STRING + r")\s*\}")
FORMAT = re.compile(r"%(?:[-+#0.*\d]*)(?:hh|ll|[hlztjL])?[diouxXfFeEgGaAcsp%]")


def dictionaries():
    source = (NATIVE / "i18n.c").read_text(encoding="utf-8")
    source = re.sub(
        r'#include "(i18n_\w+\.inc)"',
        lambda match: (NATIVE / match[1]).read_text(encoding="utf-8"),
        source,
    )
    for name, block in re.findall(r"static const Pair k(\w+)\[\] = \{(.*?)\n\};", source, re.S):
        table = {}
        for key, value in PAIR.findall(block):
            # T() uses the first matching entry.
            table.setdefault(ast.literal_eval(key), ast.literal_eval(value))
        yield name, table


class InterfaceTest(unittest.TestCase):
    def test_catalogues(self):
        tables = dict(dictionaries())
        self.assertEqual(set(tables), {"Es", "It", "PtBr", "Fr", "De", "Ru"})
        keys = set().union(*tables.values())
        for path in NATIVE.glob("*.c"):
            text = path.read_text(encoding="utf-8")
            for literal in re.findall(r"\b(?:T|textbox_reply|textbox_offer)\(\s*(" + STRING + r")", text):
                keys.add(ast.literal_eval(literal))
            # Option names and descriptions are translated inside these functions.
            for pair in re.findall(
                r"\b(?:toggle|choice)\(\w+,\s*(" + STRING + r"),\s*(" + STRING + r")", text
            ):
                keys.update(map(ast.literal_eval, pair))
        colors = (NATIVE / "mods.c").read_text(encoding="utf-8").split(
            "paint_names[HM_PAINT_COLORS] = {", 1
        )[1].split("};", 1)[0]
        keys.update(map(ast.literal_eval, re.findall(STRING, colors)))
        actions = (NATIVE / "touch.c").read_text(encoding="utf-8").split(
            "static const char *action_label", 1
        )[1].split("};", 1)[0]
        keys.update(map(ast.literal_eval, re.findall(STRING, actions)))
        for name, table in tables.items():
            with self.subTest(language=name):
                self.assertFalse(keys - table.keys(), sorted(keys - table.keys()))
                for key, translated in table.items():
                    self.assertTrue(translated.strip(), key)
                    self.assertEqual(FORMAT.findall(key), FORMAT.findall(translated), key)


    def test_milo_work_dialogue_pages(self):
        # Every status and the planner reminder should each take one page.
        source = (NATIVE / "helper.c").read_text(encoding="utf-8")
        body = source.split("static void work_dialogue(void)", 1)[1].split("\n}", 1)[0]
        messages = re.findall(r"\btextbox_reply\(\s*(" + STRING + r")", body)
        bedtime = source.split("if (step==ASLEEP && target==HELPER_TALK)", 1)[1].split("return pad", 1)[0]
        replies = re.findall(r"\btextbox_reply\(\s*(" + STRING + r")", bedtime)
        self.assertGreaterEqual(len(set(replies)), 4)
        keys = set(map(ast.literal_eval, messages + replies))
        rack = source.split("if (target==HELPER_TOOLS)", 1)[1].split("return pad", 1)[0]
        keys.add(ast.literal_eval(re.search(r"\btextbox_reply\(\s*(" + STRING + r")", rack)[1]))
        self.assertTrue(keys)
        japanese = (NATIVE / "japanese.c").read_text(encoding="utf-8")
        translations = {ast.literal_eval(k): ast.literal_eval(v) for k, v in PAIR.findall(japanese)}
        for key in keys:
            # Japanese uses double-width glyphs.
            self.assertLessEqual(len(translations[key]), 3 * 13, key)
            self.assertLessEqual(len(textwrap.wrap(key, 27)), 3, key)
        for language, table in dictionaries():
            for key in keys:
                with self.subTest(language=language, key=key):
                    self.assertLessEqual(len(textwrap.wrap(table[key], 27)), 3)

    def test_fixed_dialogues(self):
        # Two lines before the choices, three for the answer. The options
        # start at x=24, with 16px between them and a right edge at x=240.
        for file, names, choices in (
            ("wife.c", ("kAsk", "kAnswer"), "kOpts"),
            ("goddess.c", ("kShopLines",), "kShopOpts"),
        ):
            source = (NATIVE / file).read_text(encoding="utf-8")
            groups = {}
            for name in (*names, choices):
                body = re.search(r"\b" + name + r"\[\d+\] = \{(.*?)\};", source, re.S)
                groups[name] = list(map(ast.literal_eval, re.findall(STRING, body[1])))
            for language, table in dictionaries():
                with self.subTest(file=file, language=language):
                    opts = [table[key] for key in groups[choices]]
                    self.assertLessEqual(sum(map(len, opts)) + 2 * (len(opts) - 1), 27)
                    for name in names:
                        lines = groups[name]
                        text = table[" ".join(lines)]
                        self.assertLessEqual(len(textwrap.wrap(text, 27)), len(lines), text)


if __name__ == "__main__":
    unittest.main()
