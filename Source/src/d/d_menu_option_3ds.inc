// Native options reuse optres.arc. The two text layers of each row are
// the shadow and the face; the remaining four panes belong to the old scroll.
namespace {
namespace prefs = dusk::native::prefs;
#if defined(DUSK_PICA_GAME_DRAW)
bool koreanOptions() {return j2dnative::krMenuFontRecognized();}
#else
bool koreanOptions() {return false;}
#endif
constexpr int pageRows[] = {4,2,6};
struct Caption {
    const char* text[5];
    const char* korean=nullptr;
    const char* get() const {
        if(korean && koreanOptions())return korean;
        const unsigned lang = dComIfGs_getPalLanguage();
        return text[lang < 5 ? lang : 0];
    }
};
// Game font bytes, in the same order as the PAL disc. The extra captions
// use the recognized JP-KR BFN MAP3 codepoints (not UTF-8). Other fonts
// keep the original regional captions.
constexpr Caption tabs[] = {
    {{"Graphics","Grafik","Graphismes","Gr\341ficos","Grafica"},"\x94\xab\x8c\xe7"},
    {{"Sound","Ton","Son","Sonido","Audio"},"\x8e\xd0\x8c\xac"},
    {{"Controls","Steuerung","Commandes","Controles","Comandi"},"\x91\x55\x90\xd9"}
};
constexpr Caption labels[][6] = {
    {{{"Aspect Ratio","Bildformat","Format d'image","Formato","Formato"},"\x94\xab\x8c\xe7 \x8d\xef\x90\xb0"},
     {{"Frame Rate","Bildrate","Fr\351quence","Fotogramas","Fotogrammi"},"\x94\x60\x8c\x58\x90\xd1"},
     {{"Shadows","Schatten","Ombres","Sombras","Ombre"},"\x89\x76\x8c\xb0\x90\xd8"},
     {{"Show FPS","FPS anzeigen","Afficher FPS","Mostrar FPS","Mostra FPS"},"FPS \x94\x44\x8f\x62"}},
    {{{"Volume","Lautst\344rke","Volume","Volumen","Volume"},"\x90\xbb\x8c\x4d"},
     {{"Output","Ausgabe","Sortie","Salida","Uscita"},"\x92\x82\x8c\x61"}},
    {{{"Gyro Aim","Gyro-Zielen","Vis\351e gyro","Apuntar con giro","Mira giroscopio"},"\x90\xd8\x90\xca\x8c\x6d \x91\x55\x91\x77"},
     {{"Lock-on Gyro","Gyro bei Fokus","Gyro en ciblage","Giro al fijar","Giro aggancio"},"\x88\xeb\x91\x43 \x91\x55\x91\x77 \x90\xd8\x90\xca\x8c\x6d"},
     {{"Gyro Sensitivity","Gyro-Empfindl.","Sensibilit\351 gyro","Sensib. giroscopio","Sensib. giroscopio"},"\x90\xd8\x90\xca\x8c\x6d \x88\xa6\x8b\x54"},
     {{"C Stick Sensitivity","C-Stick-Tempo","Sensib. stick C","Sensib. C-Stick","Sensib. stick C"},"C \x8f\x59\x93\xbb \x88\xa6\x8b\x54"},
     {{"Invert C Stick","C-Stick umkehren","Inverser stick C","Invertir C-Stick","Inverti stick C"},"C \x8f\x59\x93\xbb \x8d\x7c\x90\xfa"},
     {{"Lock-on Type","Fokus","Vis\351e","Fijar blanco","Aggancio"},"\x88\xeb\x91\x43 \x91\x55\x91\x77 \x8d\x86\x8f\x63"}}
};
constexpr Caption onOff[] = {{{"Off","Aus","Non","No","No"},"\x89\xf2\x89\x82"},{{"On","Ein","Oui","S\355","S\354"},"\x92\xcf\x89\x82"}};
constexpr Caption yesNo[] = {{{"No","Nein","Non","No","No"},"\x8f\xc4\x8a\xcd\x90\x5f"},{{"Yes","Ja","Oui","S\355","S\354"},"\x90\x58"}};
constexpr Caption shade[] = {{{"Off","Aus","Sans","Apagadas","Disattivate"},"\x89\xf2\x89\x82"},
                             {{"Simple","Einfach","Simples","Simples","Semplici"},"\x88\xa1\x8a\xda"},
                             {{"Normal","Normal","Normales","Normales","Normali"},"\x8d\xb6\x93\x8b"}};
constexpr Caption stereoMix = {{"Stereo","Stereo","St\351r\351o","Est\351reo","Stereo"},"\x8f\x59\x93\x76\x8c\x58\x90\x5f"};
constexpr Caption target[] = {{{"Hold","Halten","Maintenir","Mantener","Tieni"},"\x8a\xa7\x8c\xa1\x89\x82"},
                              {{"Switch","Umschalten","Appuyer","Alternar","Premi"},"\x90\xfa\x94\xad"}};
constexpr Caption back = {{"Back","Zur\374ck","Retour","Volver","Indietro"},"\x8b\x79\x8c\x6d"};
constexpr Caption failed = {{"SD write failed","SD-Fehler","Erreur SD","Error de SD","Errore SD"},"SD \x90\xf8\x90\xe3 \x8f\x66\x93\xce"};
constexpr const char* axes[] = {"","X","Y","X + Y"};
void optionSound(u32 id) {
    Z2GetAudioMgr()->seStart(id,NULL,0,0,1.f,1.f,-1.f,-1.f,0);
}
}

void dMenu_Option_c::nativeRefresh() {
    const auto& s = prefs::current;
    char percent[3][12];
    std::snprintf(percent[0],12,"%u%%",s.volume);
    std::snprintf(percent[1],12,"%u%%",s.gyro);
    std::snprintf(percent[2],12,"%u%%",s.stick);
    const char* values[][6] = {
        {s.classic ? "4:3" : "5:3", s.unlocked ? "60 FPS" : "30 FPS",
         shade[s.shadows].get(), onOff[s.counter].get()},
        {percent[0], s.mono ? (koreanOptions()?"\x8c\xee\x8a\x8b":"Mono") : stereoMix.get()},
        {onOff[s.aim].get(),yesNo[s.lockGyro].get(),percent[1],percent[2],s.invert ? axes[s.invert] : onOff[0].get(),
         target[field_0x3e4 != 0].get()}
    };
    // The artwork has five pairs of value panes. Scroll those panes as
    // a window over Controls. The spare label stays in the footer.
    const int first=selection-getSelectType();
    for(int row=0;row<5;++row) {
        if(row+first>=pageRows[page]) { menuHide(row); continue; }
        menuShow(row);
        for(int layer=0;layer<2;++layer) {
            auto* label=field_0x21c[row][layer];
            auto* value=static_cast<J2DTextBox*>(mpMenuText[row][layer]->getPanePtr());
            SAFE_STRCPY(label->getStringPtr(),labels[page][row+first].get());
            SAFE_STRCPY(value->getStringPtr(),values[page][row+first]);
        }
    }
    setCursorPos(getSelectType());
}

void dMenu_Option_c::drawTabs() {
    // Draw in the old TV-check footer with an unused label from the layout.
    auto* text=field_0x21c[5][1];
    text->show();
    // Highlight the active tab with the option frame from the unused sixth row.
    auto* frame=field_0x280[5];
    frame->setBlackWhite(JUtility::TColor(12,9,2,255),JUtility::TColor(119,96,42,255));
    frame->draw(53.f+126.f*float(page),396.f,126.f,31.f,false,false,false);
    text->setBlackWhite(JUtility::TColor(0,0,0,0),JUtility::TColor(255,255,255,255));
    text->setFontSize(17,19);
    text->setCharSpace(0);
    const JUtility::TColor gold(255,211,77,255), ivory(218,208,172,255);
    auto caption=[&](float x,float width,const char* word,bool lit) {
        const auto c=lit?gold:ivory;
        text->setFontColor(c,c);
        SAFE_STRCPY(text->getStringPtr(),word);
        text->draw(x,420.f,width,HBIND_CENTER);
    };
    if(writeError) caption(0,608,failed.get(),true);
    else {
        caption(17,36,"L",true);
        for(int i=0;i<3;++i) {
            if(page==controls && i==controls) {
                char label[32];
                std::snprintf(label,sizeof label,"%s %d/%d",tabs[i].get(),selection+1,pageRows[page]);
                text->setFontSize(15,18);
                caption(53+i*126,126,label,true);
                text->setFontSize(17,19);
            } else caption(53+i*126,126,tabs[i].get(),page==i);
        }
        caption(431,36,"R",true);
        char exit[32];
        std::snprintf(exit,sizeof(exit),"B  %s",back.get());
        caption(472,124,exit,false);
    }
    text->hide();
}

void dMenu_Option_c::nativeAdjust(int direction) {
    auto& s=prefs::current;
    const auto step=[&](unsigned& n,int low) {
        n=unsigned(std::clamp(int(n)+direction*10,low,200));
    };
    switch(page) {
    case graphics:
        if(selection==0) s.classic^=1;
        if(selection==1) s.unlocked^=1;
        if(selection==2) {
            const int count=int(prefs::shadowLimit)+1;
            s.shadows=(int(s.shadows)+direction+count)%count;
        }
        if(selection==3) s.counter^=1;
        break;
    case sound:
        if(selection==0) step(s.volume,0);
        else s.mono^=1;
        prefs::publishAudio();
        break;
    case controls:
        if(selection==0) s.aim^=1;
        if(selection==1) s.lockGyro^=1;
        if(selection==2) step(s.gyro,10);
        if(selection==3) step(s.stick,30);
        if(selection==4) s.invert=(int(s.invert)+direction+4)%4;
        if(selection==5) field_0x3e4^=1;
        break;
    }
}

void dMenu_Option_c::nativeMove() {
    mpStick->checkTrigger();
    if(mDoGph_gInf_c::getFader()->getStatus()!=1 || mQuitStatus!=2) return;
    if(mDoCPd_c::getTrigB(PAD_1)) {
        if(!prefs::save() && !writeError) {
            writeError=true;
            optionSound(Z2SE_SY_CURSOR_CANCEL);
            return;
        }
        dComIfGs_setOptAttentionType(field_0x3e4);
        dusk::native_effects::shadows=prefs::current.shadows;
        mpDrawCursor->offPlayAnime(0);
        optionSound(Z2SE_SY_MENU_BACK);
        mQuitStatus=3;
        return;
    }
    const int shoulder=!!mDoCPd_c::getTrigR(PAD_1)-!!mDoCPd_c::getTrigL(PAD_1);
    const int vertical=int(mpStick->checkDownTrigger() || mDoCPd_c::getTrigDown(PAD_1))-
                       int(mpStick->checkUpTrigger() || mDoCPd_c::getTrigUp(PAD_1));
    int horizontal=int(mpStick->checkRightTrigger() || mDoCPd_c::getTrigRight(PAD_1))-
                   int(mpStick->checkLeftTrigger() || mDoCPd_c::getTrigLeft(PAD_1));
    const int held=!!mDoCPd_c::getHoldRight(PAD_1)-!!mDoCPd_c::getHoldLeft(PAD_1);
    const bool continuous=(page==sound && selection==0) ||
                          (page==controls && (selection==2 || selection==3));
    if(!held || !continuous) repeat=0;
    else if(++repeat>=12) { repeat=10; horizontal=held; }
    if(shoulder) {
        lastRow[page]=selection;
        page=Page((int(page)+shoulder+3)%3);
        selection=lastRow[page];
        repeat=0;
        optionSound(Z2SE_SY_MENU_CHANGE_WINDOW);
    } else if(vertical) {
        repeat=0;
        selection=(selection+vertical+pageRows[page])%pageRows[page];
        optionSound(Z2SE_SY_CURSOR_OPTION);
    } else if(horizontal) {
        nativeAdjust(horizontal);
        optionSound(Z2SE_SY_OPTION_SWITCH);
    } else return;
    writeError=false;
    nativeRefresh();
}
