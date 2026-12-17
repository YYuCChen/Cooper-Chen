# SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
#!/usr/bin/env python3
"""Generate only the F56 JCW 1280x480 RHMI resources (Python 3.9+, no Pillow)."""
import argparse
from pathlib import Path
import shutil
import sys
import xml.etree.ElementTree as ET
import zipfile

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
LANGS = {
    "de": "Deutsch", "en-UK": "English (UK)", "en-US": "English (US)", "es-ES": "Espanol", "es-US": "Espanol (US)",
    "fr-FR": "Francais", "fr-CA": "Francais (CA)", "it": "Italiano", "pt": "Portugues", "ru": "Russian", "pl": "Polski",
}

# (state, dashboard model, native action, title model, title text ID, focus event)
PAGES = [(10, 99, 8, 80, 260, 90), (15, 1099, 11, 82, 262, 92), (16, 2099, 13, 83, 263, 93), (17, 3099, 14, 84, 264, 94), (18,4099,19,85,265,95)]

def node(parent, tag, **attrs):
    return ET.SubElement(parent, tag, {k:str(v) for k,v in attrs.items()})

def strings(lang):
    return {
        1: 'Cooper Chen',
        260:'日常驾驶',262:'热车与润滑',263:'操控与车身动态',264:'油耗与行程',
        265:'燃油修正与三元温度',266:'故障检查',267:'诊断采集',268:'保养管理',269:'重置保养',270:'取消',271:'确认重置',272:'核对保养',
    }

def xml():
    root = ET.Element('pluginApps')
    app = node(root, 'pluginApp', applicationType='OnlineServices', applicationWeight=210,
               entryButtonFocusID=32751, insertAfterFocusID=2270, insertStateID=20, text='Cooper Chen')
    node(app,'comment'); node(node(app,'entryButton',action=8,id=1,model=3,imageModel=4,previewModel=22),'properties')
    actions = node(app,'actions'); models = node(app,'models'); events = node(app,'events'); states = node(app,'hmiStates')
    for aid in (30,31,32,34,35,36): node(actions,'raAction',id=aid)
    for mid,tid in [(3,1),(86,266),(87,267),*[(110+i,268+i) for i in range(5)]]:
        node(node(models,'textIdModel',id=mid,textId=tid),'synonyms')
    node(models,'imageIdModel',id=4,imageId=56001)
    node(models,'raPreviewModel',id=22,modelType='StatePreview',previewState=10)
    txt = strings('en')
    for sid,mid,aid,title,tid,event in PAGES:
        node(actions,'hmiAction',id=aid,target=sid); node(events,'focusEvent',id=event,target=sid)
        node(models,'raImageModel',id=mid); node(node(models,'textIdModel',id=title,textId=tid),'synonyms')
        attrs = {} if sid == 10 else {'parentId':10}
        state = node(states,'hmiState',id=sid,text=txt[1 if sid==10 else tid],textModel=3 if sid==10 else title,**attrs)
        if sid == 10:
            opt=node(state,'optionComponents')
            for i,(_,_,native,label,key,_) in enumerate(PAGES):
                node(opt,'button',action=native,id=610+i,model=label,text=txt[key])
            node(opt,'button',action=37,id=616,model=110,text=txt[268])
            node(opt,'button',action=33,id=615,model=86,text=txt[266])
        image = node(node(state,'components'),'image',id=mid+200,model=mid)
        p = node(image,'properties')
        for key,value in [(2,'false'),(3,'true'),(9,1280),(10,480),(20,0),(21,0)]: node(p,'property',id=key,value=value)
    node(actions,'hmiAction',id=33,target=23)
    for mid in (101,102,103):node(models,'raDataModel',id=mid)
    node(models,'raBoolModel',id=104)
    node(models,'raListModel',id=105)
    node(models,'raListModel',id=106,modelType='HeaderAndDetail')
    node(events,'focusEvent',id=96,target=24)
    menu=node(node(states,'hmiState',id=23,parentId=10,text=txt[266],textModel=86),'components')
    node(menu,'button',id=620,action=30,text='手动检查',model=101)
    node(menu,'list',id=621,action=31,model=105)
    node(menu,'checkbox',id=622,action=32,model=104,text=txt[267],textModel=102)
    detail=node(node(states,'hmiState',id=24,parentId=23,text='故障详情',textModel=103),'components')
    node(detail,'list',id=623,model=106)
    node(actions,'hmiAction',id=37,target=25)
    for ev,sid,par,title,mid,cid in [(98,25,10,110,107,624),(97,26,25,114,108,626)]:
        node(events,'focusEvent',id=ev,target=sid)
        node(models,'raListModel',id=mid)
        c=node(node(states,'hmiState',id=sid,parentId=par,text=txt[title+158],textModel=title),'components')
        if sid==26:node(c,'button',id=627,action=35,model=112,text=txt[270])
        node(c,'list',id=cid,model=mid)
        node(c,'button',id=cid+(1 if sid==25 else 2),action=34 if sid==25 else 36,model=111 if sid==25 else 113,text=txt[269 if sid==25 else 271])
    ids=[n.get("id") for n in root.iter() if 'id' in n.attrib and n.tag!='property']
    assert len(ids)==len(set(ids))
    for k,parent in [('action',actions),('model',models),('target',states),('parentId',states),('textModel',models),('previewState',states)]:
        assert all(n.get(k) in {v.get('id') for v in parent} for n in root.iter() if k in n.attrib)
    ET.indent(root, space='  ')
    return ET.tostring(root,encoding='utf-8',xml_declaration=True) + b'\n'

def archive(path, members):
    with zipfile.ZipFile(path,'w') as z:
        for name,data in members.items():
            info = zipfile.ZipInfo(name); info.create_system=3; info.external_attr=0o100644 << 16
            z.writestr(info,data,compress_type=zipfile.ZIP_DEFLATED)

def generate(out):
    out.mkdir(parents=True,exist_ok=True)
    (out/'CooperChen.xml').write_bytes(xml())
    shutil.copyfile(ROOT/'plugin/CooperChen.manifest',out/'CooperChen.manifest')
    archive(out/'CooperChen_ALL_Images.zip',{'56001.png':(ROOT/'res/row_icon_63x54.png').read_bytes()})
    langs={}
    all_langs = {**LANGS, 'zh-CN': 'Chinese (Simplified)', 'zh-cn': 'Chinese (Simplified)', 'zh-TW': 'Chinese (Traditional)'}
    for lang,name in all_langs.items():
        rows={100000:name,**strings('en')}
        langs[lang+'.txt']=''.join(f'{k}={v}\n' for k,v in rows.items()).encode('utf-8')
    archive(out/'CooperChen_ALL_Texts.zip',langs)

if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__); parser.add_argument('output',type=Path)
    generate(parser.parse_args().output)
