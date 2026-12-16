"""plan_prompt.py FOLDER KEY ...: the finished prompt of each key as FOLDER/prompt_<KEY>.txt (PROMPT_PLAN.txt + plan_texts.json)."""
import json, sys
G = 'F:/SUN-DEV/modernization/graphics/garrison_art/'; t = open(G + 'PROMPT_PLAN.txt', encoding='utf8').read(); j = json.load(open(G + 'plan_texts.json', encoding='utf8'))
for k in sys.argv[2:]:
    p = t.replace('{MATERIALS}', j[k]['materials']).replace('{BUILDING}', j[k]['building']); open('%s/prompt_%s.txt' % (sys.argv[1], k), 'w', encoding='utf8', newline='\n').write(p); print(k, len(p), j[k]['ref'])
