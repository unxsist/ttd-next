#!/bin/bash
# Run the prototype's self-test (ui/prototype/js/selftest.js) in headless Chromium for each era and print the result.
cd "$(dirname "$0")/../.."
status=0
for era in 1905 1960 2040; do
  out=$(chromium --headless --hide-scrollbars --window-size=2560,1527 --virtual-time-budget=6000 --allow-file-access-from-files --dump-dom \
    "file://$PWD/ui/prototype/index.html?selftest&era=$era" 2>/dev/null | sed -n '/<pre id="selftest">/,/<\/pre>/p' | sed 's/<[^>]*>//g; s/&gt;/>/g; s/&amp;/\&/g')
  echo "era $era: $(echo "$out" | head -1)"
  echo "$out" | grep -E "^FAIL|^ERRORS" -A20 | head -30
  echo "$out" | grep -q "SELFTEST PASSED" || status=1
done
exit $status
