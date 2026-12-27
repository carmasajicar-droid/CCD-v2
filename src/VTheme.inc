inline File finishFile(){return ccd::paths::roaming().getChildFile("ui-finish.txt");}
inline String finishName(int i){return i==1?"Glacier":i==2?"Solar Tape":"Black Chrome";}
inline int readFinish(){
 auto file=finishFile();
 if(file.getSize()>64||file.isSymbolicLink())return 0;
 auto value=file.loadFileAsString().trim();
 return value==finishName(1)?1:value==finishName(2)?2:0;
}

// A single message-thread palette per loaded module. Invalidate every open
// editor synchronously. A fresh session reads the shared UI preference once.
struct FinishState {
 struct Listener {
   virtual void finishChanged()=0;
   virtual ~Listener()=default;
 };
 ListenerList<Listener> listeners;
 FinishState(){palette(readFinish());}
 bool advance(){
   palette((chrome::theme+1)%3);
   listeners.call([](Listener& listener){listener.finishChanged();});
   auto file=finishFile();
   return !file.isSymbolicLink()&&file.getParentDirectory().createDirectory().wasOk()
       &&file.replaceWithText(finishName(chrome::theme));
 }
};
