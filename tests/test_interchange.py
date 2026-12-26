"""Testes locais do formato do editor, somente com dados fictícios."""
import tempfile, pathlib, struct, sys
from copy import deepcopy
sys.path.insert(0,str(pathlib.Path(__file__).resolve().parents[1]))
import socrates_fluxos as s
count=0
def ck(cond):
    global count
    assert cond
    count+=1
def rejects(f):
    global count
    try: f()
    except (ValueError,TypeError,KeyError,struct.error,OSError): count+=1
    else: raise AssertionError("expected rejection")
def doc(kind,actions):
    return dict(schema=1,tipo=kind,largura=320,altura=480,comandos=actions)
def main():
    with tempfile.TemporaryDirectory() as d:
        p=pathlib.Path(d); f=p/'fixture.j5fluxo'
        obj=doc('.j5fluxo',[dict(type=2,ms=500,name='Espera fictícia'),dict(type=7,text='Teste 漢字')])
        s.write_doc(f,obj); raw=f.read_bytes(); got=s.read_doc(f)
        ck(len(got['comandos'])==2);ck(got['comandos'][0]['ms']==500);ck(got['comandos'][1]['text']=='Teste 漢字')
        ck(got['largura']==320);ck(got['altura']==480)
        rejects(lambda:s.write_doc(f,obj));ck(f.read_bytes()==raw)
        g=p/'relative.j5fluxo';s.write_doc(g,doc('.j5fluxo',[dict(type=3,mode=3,other=[20,-15,0,0])]))
        ck(s.read_doc(g)['comandos'][0]['other'][:2]==[20,-15])
        ck(g.read_bytes()[:16]==('J5FLOW9'+'\0').encode('utf-16-le'))
        h=p/'multiple.j5fluxo';s.write_doc(h,doc('.j5fluxo',[dict(type=1,tpl2=[1,1,5,5])]))
        ck(h.read_bytes()[:16]==('J5FLW10'+'\0').encode('utf-16-le'))
        ck(s.read_doc(h)['comandos'][0]['tpl2']==[1,1,5,5])
        for name,change in [('size',{'largura':641}),('schema',{'schema':2}),('type',{'tipo':'.j5bloco'}),('empty',{'comandos':[]}),('bad',{'comandos':[{'type':99}]}),('dest',{'comandos':[{'type':2,'yes':2}]}),('drag',{'comandos':[{'type':3,'drag_flags':3}]}),('offset',{'comandos':[{'type':3,'mode':3,'other':[5000,0,0,0]}]}),('text',{'comandos':[{'type':7,'text':'a'*160}]}),('recorte',{'comandos':[{'type':1,'pixels':'!!@@'}]})]:
            v=deepcopy(obj);v.update(change);out=p/(name+'.j5fluxo');rejects(lambda:s.write_doc(out,v));ck(not out.exists())
        b=p/'bloco.j5bloco';s.write_doc(b,doc('.j5bloco',[dict(type=17,name='Grupo',loop_last=3),dict(type=2,ms=12),dict(type=18)]));ck(len(s.read_doc(b)['comandos'])==3)
        rejects(lambda:s.write_doc(p/'broken.j5bloco',doc('.j5bloco',[dict(type=18)])))
        for name,content in [('trunc',raw[:-1]),('marker',b'X'*16+raw[16:]),('zero',raw[:24]+b'\0'*4+raw[28:])]:
            t=p/(name+'.j5fluxo');t.write_bytes(content);rejects(lambda:s.read_doc(t))
        for bad in ('../foo','../foo.j5fluxo','/etc/passwd','C:foo','foo.','foo ','','..'):
            rejects(lambda:s.safe_child(p,bad))
        ck(s.safe_child(p,'new.j5fluxo')==p/'new.j5fluxo')
        link=p/'link.j5fluxo'
        try: link.symlink_to(f)
        except OSError: print("Teste de link simbólico não executado: sem permissão.")
        else: rejects(lambda:s.safe_child(p,link.name))
    print(f"{count} verificações aprovadas; sem ADB ou rede.")
if __name__=='__main__': main()
