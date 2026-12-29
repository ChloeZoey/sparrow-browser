. $1/lib.sh; profile sec5
{ echo evil.test; echo bad.sparrow-qa-nonexistent-zz.com; seq -f 'x%g.invalid' 200; } | sort > $P/data/sparrow/security/phishing.hosts
go() { rm -f $P/data/sparrow/session; start "$@"; pause 7; }
for u in http://evil.test/x http://login.evil.test/x 'http://a.b.EVIL.test./x' http://notevil.test/x http://evil.test.example/x http://login.bad.sparrow-qa-nonexistent-zz.com/ http://sparrow-qa-nonexistent-zz.com/ http://www.sparrow-qa-nonexistent-zz.com/ http://evil.test/%zz 'http://evil.test/?q=100%' http://evil.test/%FF http://a%FF@evil.test/; do go "$u"; echo "   $u -> $(title | cut -c1-30)"; stop; done
