from pathlib import Path
p=Path(r"D:\Development\AegisMem-KiCad\Self-Healing-Embedded-System\hardware\kicad\aegismem-rev-a\generate_schematic.py")
s=p.read_text(encoding="utf-8-sig")
s=s.replace('sch.labels.add(net, (p.x, p.y), rotation=rot, size=1.0)',
            'sch.labels.add(net, (p.x, 2*c.position.y - p.y), rotation=rot, size=1.0)')
s=s.replace('add("J3","Connector_Generic:Conn_01x02","3V3 INPUT ONLY",(65,165),"Connector_PinHeader_2.54mm:PinHeader_1x02_P2.54mm_Vertical")',
'''add("J3","Connector_Generic:Conn_01x02","3V3 INPUT ONLY",(65,165),"Connector_PinHeader_2.54mm:PinHeader_1x02_P2.54mm_Vertical")
add("P1","power:PWR_FLAG","PWR_FLAG",(50,180),"")
add("P2","power:PWR_FLAG","PWR_FLAG",(55,180),"")''')
s=s.replace('for pin,net in mcu.items(): label_pin("U1",pin,net)',
'''for pin,net in mcu.items(): label_pin("U1",pin,net)
label_pin("P1","1","+3V3"); label_pin("P2","1","GND")
for pin in ["2","3","6","7","8","9","18","21","22","25","26","27","28","29","30","31"]:
    c=parts["U1"]; p=c.get_pin_position(pin); sch.no_connects.add((p.x,2*c.position.y-p.y))''')
s=s.replace('print("COMPONENTS",len(parts),"LABELS",len(list(sch.labels.all())),"TEXTS",len(list(sch.texts.all())))',
            'print("COMPONENTS",len(parts),"LABELS",len(list(sch.labels.all())))')
p.write_text(s,encoding="utf-8")
