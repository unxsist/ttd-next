#!/bin/bash
# Check the prototype: syntax of every script, then the self-test (ui/prototype/js/selftest.js) in headless
# Chromium for each era. Exits non-zero on any failure. Run this before committing prototype changes.
cd "$(dirname "$0")/../.."
status=0
for f in ui/prototype/js/*.js; do node --check "$f" || status=1; done
for era in 1905 1960 2040; do
  out=$(chromium --headless --hide-scrollbars --window-size=2560,1527 --virtual-time-budget=6000 --allow-file-access-from-files --dump-dom \
    "file://$PWD/ui/prototype/index.html?selftest&era=$era" 2>/dev/null | sed -n '/<pre id="selftest">/,/<\/pre>/p' | sed 's/<[^>]*>//g; s/&gt;/>/g; s/&amp;/\&/g')
  if [ -z "$out" ]; then echo "era $era: NO RESULT (the page did not finish loading: a script error?)"; status=1; continue; fi
  echo "era $era: $(echo "$out" | head -1)"
  echo "$out" | grep -E "^FAIL|^ERRORS" -A20 | head -30
  echo "$out" | grep -q "SELFTEST PASSED" || status=1
done
exit $status
