#pragma once
#if defined(DUSK_PICA_GAME_DRAW)
namespace j2dnative {
enum class KrTextScope : unsigned { normal, dialogue, hud, map };
KrTextScope setKrTextScope(KrTextScope scope);
class ScopedKrText {
    KrTextScope previous;
public:
    explicit ScopedKrText(KrTextScope scope):previous(setKrTextScope(scope)){}
    ~ScopedKrText(){setKrTextScope(previous);}
    ScopedKrText(const ScopedKrText&)=delete;
    ScopedKrText& operator=(const ScopedKrText&)=delete;
};
}
#endif
