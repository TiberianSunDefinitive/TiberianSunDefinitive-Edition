/^## /{ch=substr($0,4);stop=0;order[++n]=ch;next}
/^### Prepared, not installed/{stop=1}
ch!="" && !stop && /^- \*\*/{c[ch]++}
END{for(i=1;i<=n;i++){printf "%d %s\n",c[order[i]],order[i]}}
