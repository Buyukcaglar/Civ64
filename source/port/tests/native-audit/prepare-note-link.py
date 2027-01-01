from pathlib import Path
import sys
source=Path(sys.argv[1]).resolve()
lines=source.read_text().splitlines()
for line in lines:
    if not Path(line.strip().strip('"')).is_file():
        raise SystemExit('Missing product object: '+line)
Path(sys.argv[2]).write_text('\n'.join(lines)+'\n')
