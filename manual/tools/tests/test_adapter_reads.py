from pathlib import Path
import sys
import tempfile
import unittest


TOOLS = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(TOOLS))

import commands_engine
import extract_engine
import section_selectors


READER = """
namespace {
	void Load_Config(void)
	{
		CCINIClass ini;
		int a = ini.Get_Int(SECTION, "Plain", 3);
		Read_Per_Difficulty(ini, "Helper", values, 1, 9);
		RuleINI->Get_Bool("General", "ThroughPointer", false);
	}
}
"""


class DeclaredReadTests(unittest.TestCase):
    def extract(self, options, text=READER):
        with tempfile.TemporaryDirectory() as folder:
            path = Path(folder) / "reader.cpp"
            path.write_text(text, encoding="latin-1")
            records, _ = extract_engine.extract_globals(
                str(path), "Reader", [":Load_Config"],
                {"file": "rules.ini", "group": "readers", **options})
        return {record["key"]: record for record in records}

    def test_an_indented_free_function_is_found(self):
        records = self.extract({
            "section_vars": {"SECTION": section_selectors.literal("Readers")}})
        self.assertIn("Plain", records)

    def test_a_pointer_receiver_is_read_like_an_object(self):
        records = self.extract({
            "section_vars": {"SECTION": section_selectors.literal("Readers")}})
        self.assertEqual(
            records["ThroughPointer"]["section_expr"],
            section_selectors.literal("General"))

    def test_a_declared_key_needs_its_spelling_in_the_method_body(self):
        records = self.extract({
            "section_vars": {"SECTION": section_selectors.literal("Readers")},
            "declared": [
                {"key": "Helper", "section": "SECTION"},
                {"key": "Absent", "section": "SECTION"},
            ]})
        self.assertIn("Helper", records)
        self.assertNotIn("Absent", records)

    def test_only_declared_skips_the_typed_reads(self):
        records = self.extract({
            "only_declared": True,
            "section_vars": {"SECTION": section_selectors.literal("Readers")},
            "declared": [{"key": "Helper", "section": "SECTION"}]})
        self.assertEqual(set(records), {"Helper"})


INIT = """
void Init_Commands(void)
{
	AllCommands.Add(new FirstCommandClass);
	const CommandClass * counted[3];
	for (int number = 0; number < 3; number++) {
		counted[number] = new CountedCommandClass(number + 1);
		AllCommands.Add(counted[number]);
	}
	const CommandClass * made = Make_Command();
	AllCommands.Add(made);
	const CommandClass * many[2];
	for (int index = 0; index < 2; index++) {
		many[index] = Make_Numbered_Command(index);
		AllCommands.Add(many[index]);
	}
}
"""


class RegistrationShapeTests(unittest.TestCase):
    def test_loops_and_factories_expand_to_one_registration_each(self):
        records = commands_engine._registrations(INIT, "Init_Commands")
        self.assertEqual(
            [(row["class"], row["parameter"], row.get("factory"), row.get("arguments"))
             for row in records],
            [
                ("FirstCommandClass", None, None, None),
                ("CountedCommandClass", "1", None, None),
                ("CountedCommandClass", "2", None, None),
                ("CountedCommandClass", "3", None, None),
                (None, None, "Make_Command", ""),
                (None, None, "Make_Numbered_Command", "0"),
                (None, None, "Make_Numbered_Command", "1"),
            ])


if __name__ == "__main__":
    unittest.main()
