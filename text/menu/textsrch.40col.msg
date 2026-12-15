@CENTER@yhBoolean Search Syntaxn

 Combine search terms with:

  hgword1 & word2 n  both present (hyANDn)
  hgword1 | word2 n  either present (hyORn)
  hg! word        n  absent (hyNOTn)
  hg( ... )       n  grouping
  hg"word"        n  whole word only
  hg"a & b"       n  literal text

 The hyANDn, hyORn, hyNOTn keywords work too.
 hyNOTn goes first, then hyANDn, then hyORn.
 Case is ignored.

 hcExamplesnhw:n
  gyahoo and NOT bouncedn
    'yahoo' but not 'bounced'
  g(spam | scam) & ! sysopn
    spam/scam without 'sysop'
  g"smith & jones"n
    the literal phrase
