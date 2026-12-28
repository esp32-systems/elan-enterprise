#!/usr/bin/env python3
# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      machine.py
#       Purpose :   What belongs to the Enterprise in control.py.
#       Date :      27th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************
#
#       control.py is the same in every emulator. The settings, and what they do, are at its start.
#
# *******************************************************************************************
# *******************************************************************************************

from control import *

NAME = "the Enterprise"
GREETING = "ENTERPRISECONTROL"
ROMS = "elan-enterprise"
HAS = "try sound regs load type joy menu"
FRAME_RATE = 50
PARTS = [("Z80","the Z80"),("Nick","making the picture"),("Dave","the sound, timers and tape")]
REGISTERS = ["AF","BC","DE","HL","IX","IY","SP","PC","AF'","BC'","DE'","HL'","I","R","IM","IFF"]
FLAGS = ("AF","SZ5H3PNC")
JOYSTICK = { "up":0x01,"down":0x02,"left":0x04,"right":0x08,"fire":0x10 }
JOYSTICK_WORD = "JOY"
LOAD_AT = None
TYPING = None

ALIASES.update({ "in":"disk","com":"start","diska":"disk a","diskb":"disk b","diskc":"disk c","diskd":"disk d" }) # Old words for them

DRIVES = { "a":"1","b":"2","c":"3","d":"4" }                                    # As PUT and IN number them

def Inside(link,what):                                                          # What is in a place, "" nothing
    reply = link.Command("IN")
    return { int(place,16):Text(name) for place,name in (item.split(":") for item in reply.split(",") if item != "") }.get(int(what),"")

def InDrive(link,drive,name = None):
    if name is not None: link.Command("PUT",drive,*([] if TakenOut(name) else [ Name(name) ]),timeout = 60)
    return Inside(link,drive)

@Command("cart [name | -]","what cartridge is in, or change it, and restart","media",(0,1))
def Cart(link,storage,words,args):
    if words: link.Command("PUT","0",Name("-" if TakenOut(words[0]) else words[0]),timeout = 60)
    ShowIn("cartridge",Inside(link,0))

@Command("tape [name | -]","what tape is in, or change it","media",(0,1))
def Tape(link,storage,words,args):
    ShowIn("tape",InDrive(link,"5",*words))

@Command("start <file>","start a .com file that is on the storage","media",(1,1))
def Start(link,storage,words,args):
    link.Command("PUT","6",Name(words[0]),timeout = 60)

def SpeedName(n):                                                               # (Its speed is the Z80's.)
    return "Flat out" if n == 0 else "{0}MHz".format(n)

@Command("reset [cold]","reset the Enterprise ; cold clears the memory",words = (0,1))
def ResetCommand(link,storage,words,args):
    link.Command("RESET",*(["1"] if words else []))

@Command("pages","the segments in the Z80's pages, and Nick's table","memory")
def PagesCommand(link,storage,words,args):
    values = link.Command("PAGES").split()
    print("Pages {0}  line parameter table {1}".format(" ".join(values[:4]),values[4]))
