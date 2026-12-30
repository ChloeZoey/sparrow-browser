#!/bin/bash
# Ending Sparrow from outside (logging out, shutting down: SIGTERM) while each of its questions is open.
# It has to be a normal exit: code 0, quickly, and "Empty the page cache when Sparrow closes" carried out.
. "$(dirname "$0")/monkey-aim.sh"
aim ending '
fresh; ending "nothing open"
fresh; key ctrl+shift+o; at Bookmarks 60 110; at Bookmarks 213 370; win "Edit bookmark"; shot edit; ending "editing a bookmark"
fresh; key ctrl+shift+o; at Bookmarks 60 110; at Bookmarks 293 370; top; shot delete; ending "deleting a bookmark"
fresh; key ctrl+shift+o; at Bookmarks 55 413; win "Import bookmarks"; ending "importing bookmarks (file dialog)"
fresh; settings 9; at "Sparrow settings" 366 169; win "Choose"; top; ending "importing data (file dialog)"
fresh; settings 9; at "Sparrow settings" 260 169; win "Export my data"; ending "exporting data"
fresh; settings 5; at "Sparrow settings" 68 26; type "clear browsing"; sleep .8; key Return; sleep 1; key Return; sleep 1; top; shot clear; ending "clearing data"
fresh; key ctrl+p; win Print; ending "printing"
fresh; key ctrl+d; sleep 1; shot star; ending "the editor under the star"
fresh; click 125 126; win "$"; top; ending "Download this file?"
fresh; click 125 126; at "$" 400 165; win Downloads; ending "a download running"
fresh; click 125 126; at "$" 400 165; win Downloads; key Escape; sleep .5; key ctrl+q; sleep 1; top; shot quit; ending "Quit? a download is running"
'
