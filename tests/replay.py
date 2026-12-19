import csv
import io
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from record import record

out = io.StringIO()
with open(Path(__file__).with_name("demo.txt")) as src:
    record(["bad", "ENV1,1,1,1,1,6,0", *src], out)
rows = list(csv.DictReader(io.StringIO(out.getvalue())))
assert len(rows) == 9
assert rows[3]["event"] == "CHANGE" and rows[3]["state"] == "HOT"
assert rows[4]["temp_c"] == "" and rows[4]["light_pct"] == "46"
assert rows[-1]["light_pct"] == "" and rows[-1]["sequence_break"] == "1"
print("PASS replay")
