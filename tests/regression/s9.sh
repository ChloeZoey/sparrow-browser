. $1/lib.sh; profile sec9
# The buttons of the "can't open page" page are for the user: a frame in a page must not press them
# (one gives up encryption for the site around it). One load: ignored. Many: it was obeyed.
start $H/errlink; pause 9; echo "loads of a page whose frame says sparrow-error:retry: $(grep -c 'REQ /errlink' $S/server.log)"; stop
