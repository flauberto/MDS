// MDS (Windows) - central de producao e palco: sessao por cenas, mixer, roteamento
#include "Panels.h"

namespace desk
{
static const char* audioWildcard = "*.wav;*.aif;*.aiff;*.flac;*.ogg;*.mp3";
static const char* followGlyph[5] = { "", "\xe2\x86\x92", "\xe2\x86\xbb", "\xe2\x96\xa0", "\xe2\x87\xa4" };
static StringArray followNames() { return { "Nenhuma", U ("Pr\xc3\xb3xima cena"), "Repetir esta cena", "Parar", "Voltar para a primeira cena" }; }

//======================================================================================
// Grade de sessao: linhas = cenas, colunas = trilhas
class SessionView : public Component, public FileDragAndDropTarget
{
public:
    static constexpr int sceneW = 176, colW = 116, rowH = 30, headH = 30;
    explicit SessionView (App& a) : app (a) {}

    int idealWidth() const  { return sceneW + ((int) app.song().tracks.size() + 1) * colW + 8; }
    int idealHeight() const { return headH + ((int) app.song().scenes.size() + 1) * rowH + 8; }

    Rectangle<int> cellRect (int scene, int track) const { return { sceneW + track * colW, headH + scene * rowH, colW, rowH }; }
    Rectangle<int> sceneRect (int scene) const { return { 0, headH + scene * rowH, sceneW, rowH }; }

    static Colour trackColour (const bt::Song& s, int t) { return s.tracks[(size_t) t].isCue ? col::cue : col::track (t); }

    void paint (Graphics& g) override
    {
        auto& s = app.song(); auto& e = app.engine;
        const int nT = (int) s.tracks.size(), nS = (int) s.scenes.size();
        const bool blink = (Time::getMillisecondCounter() / 220) % 2 == 0;
        const Colour slot (0xff1d1f23), well (0xff0e0f11);
        g.fillAll (col::bg);

        g.setFont (FontOptions (10.5f, Font::bold)); g.setColour (col::dim);
        g.drawText ("CENAS", 8, 0, sceneW, headH, Justification::centredLeft);
        for (int t = 0; t < nT; ++t)
        {
            auto r = Rectangle<int> (sceneW + t * colW, 0, colW - 2, headH - 2).translated (1, 1);
            auto& tr = s.tracks[(size_t) t];
            g.setColour (col::panel); g.fillRoundedRectangle (r.toFloat(), radius);
            g.setColour (trackColour (s, t)); g.fillRoundedRectangle (r.removeFromBottom (3).toFloat(), 1.5f);
            if (tr.isCue) { g.setFont (FontOptions (9.5f, Font::bold)); g.drawText ("GUIA", r.removeFromRight (34).reduced (4, 0), Justification::centredRight); }
            g.setColour (col::text); g.setFont (FontOptions (12.5f, Font::bold));
            g.drawFittedText (tr.name, r.reduced (7, 0), Justification::centredLeft, 1);
        }
        {
            auto r = Rectangle<int> (sceneW + nT * colW, 0, colW - 2, headH - 2).translated (1, 1);
            g.setColour (col::line); { Path pp; pp.addRoundedRectangle (r.toFloat().reduced (0.5f), radius); const float d[2] = { 3.0f, 3.0f }; PathStrokeType (1.0f).createDashedStroke (pp, pp, d, 2); g.fillPath (pp); }
            drawIcon (g, Icon::plus, r.removeFromLeft (26).toFloat().reduced (9), col::dim);
            g.setColour (col::dim); g.setFont (FontOptions (12.5f)); g.drawText ("Trilha", r, Justification::centredLeft);
            if (nT == 0)
            {
                g.setColour (col::dim); g.setFont (FontOptions (13.0f));
                g.drawFittedText (U ("Sem trilhas ainda. Arraste arquivos de \xc3\xa1udio (stems) para esta \xc3\xa1rea\nou clique em \"+ Trilha\" para come\xc3\xa7" "ar."),
                                  Rectangle<int> (sceneW + colW + 20, headH + 4, 420, 48), Justification::topLeft, 3);
            }
        }

        const int cur = e.uiScene.load(), queued = e.uiQueuedScene.load();
        for (int i = 0; i < nS; ++i)
        {
            auto& sc = s.scenes[(size_t) i];
            auto r = sceneRect (i).reduced (1);
            const bool isCur = i == cur, isQ = i == queued;
            g.setColour (isCur ? col::raised : col::panel); g.fillRoundedRectangle (r.toFloat(), radius);
            if (isCur && sc.bars > 0)
            {
                g.setColour (col::play);
                g.fillRect (r.getX(), r.getBottom() - 2, (int) (r.getWidth() * jlimit (0.0f, 1.0f, (float) (e.uiSceneBar.load() + 1) / (float) sc.bars)), 2);
            }
            auto btn = r.removeFromLeft (rowH - 1);
            g.setColour (isCur ? col::play : (isQ && blink ? col::queued : well)); g.fillRoundedRectangle (btn.toFloat(), radius);
            drawIcon (g, Icon::play, btn.toFloat().reduced (8.5f), isCur || (isQ && blink) ? well : col::text);
            auto info = r.removeFromRight (50);
            g.setColour (col::dim); g.setFont (FontOptions (11.0f));
            g.drawText (String (sc.bars) + " c " + U (followGlyph[jlimit (0, 4, sc.follow)]), info.reduced (5, 0), Justification::centredRight);
            g.setColour (col::text); g.setFont (FontOptions (13.0f, isCur ? Font::bold : Font::plain));
            g.drawFittedText (sc.name, r.reduced (7, 0), Justification::centredLeft, 1);

            for (int t = 0; t < nT; ++t)
            {
                auto c = cellRect (i, t).reduced (1);
                auto& clip = s.clips[(size_t) i][(size_t) t];
                const bool playingHere = t < 64 && e.uiTrackClip[t].load() == i;
                const bool queuedHere = (t < 64 && e.uiTrackQueued[t].load() == i) || (isQ && ! clip.empty());
                if (clip.empty()) { g.setColour (slot); g.fillRoundedRectangle (c.toFloat(), radius); continue; }
                const Colour tc = trackColour (s, t);
                g.setColour (playingHere ? tc : tc.withMultipliedSaturation (0.75f).withMultipliedBrightness (0.72f)); g.fillRoundedRectangle (c.toFloat(), radius);
                auto lb = c.removeFromLeft (24);
                g.setColour (well.withAlpha (0.45f)); g.fillRoundedRectangle (lb.toFloat(), radius);
                drawIcon (g, Icon::play, lb.toFloat().reduced (6.5f), playingHere ? col::play : (queuedHere && blink ? col::queued : Colours::white.withAlpha (0.8f)));
                if (clip.loop) drawIcon (g, Icon::loop, c.removeFromRight (18).toFloat().reduced (4), well);
                g.setColour (well); g.setFont (FontOptions (12.0f, playingHere ? Font::bold : Font::plain));
                g.drawFittedText (File (clip.file).getFileNameWithoutExtension(), c.reduced (5, 0), Justification::centredLeft, 1);
            }
        }
        // linha final: + Cena e botoes de parada por trilha
        auto add = sceneRect (nS).reduced (1);
        g.setColour (col::line); { Path pp; pp.addRoundedRectangle (add.toFloat().reduced (0.5f), radius); const float d[2] = { 3.0f, 3.0f }; PathStrokeType (1.0f).createDashedStroke (pp, pp, d, 2); g.fillPath (pp); }
        drawIcon (g, Icon::plus, add.removeFromLeft (rowH - 1).toFloat().reduced (9.5f), col::dim);
        g.setColour (col::dim); g.setFont (FontOptions (12.0f)); g.drawText ("Cena", add.reduced (7, 0), Justification::centredLeft);
        for (int t = 0; t < nT; ++t)
        {
            auto c = cellRect (nS, t).reduced (1);
            g.setColour (col::panel); g.fillRoundedRectangle (c.toFloat(), radius);
            const bool active = t < 64 && e.uiTrackClip[t].load() >= 0;
            drawIcon (g, Icon::stop, c.toFloat().withSizeKeepingCentre (10, 10), active ? col::stop : col::dim.withAlpha (0.6f));
        }
    }

    void mouseDown (const MouseEvent& ev) override
    {
        auto& s = app.song();
        const int nT = (int) s.tracks.size(), nS = (int) s.scenes.size();
        const auto p = ev.getPosition();
        const int row = p.y < headH ? -1 : (p.y - headH) / rowH;
        const int colI = p.x < sceneW ? -1 : (p.x - sceneW) / colW;
        const bool menu = ev.mods.isPopupMenu();

        if (row == -1 && colI >= 0)
        {
            if (colI == nT) addTrack();
            else if (colI < nT && (menu || ev.getNumberOfClicks() > 1)) trackMenu (colI);
        }
        else if (colI == -1 && row >= 0)
        {
            if (row == nS) addScene();
            else if (row < nS) { if (menu) sceneMenu (row); else app.engine.launchScene (row); }
        }
        else if (row >= 0 && colI >= 0 && colI < nT)
        {
            if (row == nS) app.engine.stopTrack (colI);
            else if (row < nS)
            {
                auto& clip = s.clips[(size_t) row][(size_t) colI];
                if (clip.empty()) chooseClip (row, colI);
                else if (menu) clipMenu (row, colI);
                else app.engine.launchClip (row, colI);
            }
        }
    }

    bool isInterestedInFileDrag (const StringArray&) override { return true; }
    void filesDropped (const StringArray& files, int x, int y) override
    {
        auto& s = app.song();
        int row = jmax (0, (y - headH) / rowH), colI = jmax (0, (x - sceneW) / colW);
        if (row >= (int) s.scenes.size()) { s.scenes.push_back ({}); s.scenes.back().name = "Cena " + String ((int) s.scenes.size()); row = (int) s.scenes.size() - 1; }
        StringArray sorted (files); sorted.sort (true);
        for (auto& f : sorted)
        {
            if (! File (f).hasFileExtension ("wav;aif;aiff;flac;ogg;mp3")) continue;
            if (colI >= (int) s.tracks.size()) { bt::Track t; t.name = File (f).getFileNameWithoutExtension(); nameCue (t); s.tracks.push_back (t); }
            s.normalise();
            s.clips[(size_t) row][(size_t) colI].file = f;
            ++colI;
        }
        app.changed (true); if (app.refreshAll) app.refreshAll();
    }

    static void nameCue (bt::Track& t)
    {
        const auto n = t.name.toLowerCase();
        if (n.contains ("click") || n.contains ("guia") || n.contains ("guide") || n.contains ("cue")) t.isCue = true;
    }

    void addTrack()
    {
        auto& s = app.song(); bt::Track t; t.name = "Trilha " + String ((int) s.tracks.size() + 1);
        s.tracks.push_back (t); app.changed (true); if (app.refreshAll) app.refreshAll();
    }
    void addScene()
    {
        auto& s = app.song(); bt::Scene sc; sc.name = "Cena " + String ((int) s.scenes.size() + 1);
        s.scenes.push_back (sc); app.changed (true); if (app.refreshAll) app.refreshAll();
    }

private:
    void chooseClip (int row, int colI)
    {
        chooser.reset (new FileChooser (U ("Escolha o \xc3\xa1udio do clipe"), {}, audioWildcard));
        chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [this, row, colI] (const FileChooser& fc)
        {
            auto f = fc.getResult(); auto& s = app.song();
            if (! f.existsAsFile() || row >= (int) s.scenes.size() || colI >= (int) s.tracks.size()) return;
            s.clips[(size_t) row][(size_t) colI].file = f.getFullPathName();
            app.changed (true); repaint();
        });
    }
    void clipMenu (int row, int colI)
    {
        auto& clip = app.song().clips[(size_t) row][(size_t) colI];
        PopupMenu m;
        m.addItem (1, "Repetir em loop", true, clip.loop); m.addItem (2, U ("Volume do clipe\xe2\x80\xa6")); m.addItem (3, U ("Trocar arquivo\xe2\x80\xa6")); m.addSeparator(); m.addItem (4, "Remover clipe");
        m.showMenuAsync ({}, [this, row, colI] (int r)
        {
            auto& s = app.song(); if (row >= (int) s.scenes.size() || colI >= (int) s.tracks.size()) return;
            auto& c = s.clips[(size_t) row][(size_t) colI];
            if (r == 1) { c.loop = ! c.loop; app.changed (false); }
            else if (r == 2) prompt ("Volume do clipe (dB)", { { "dB (-24 a +12)", String (c.gainDb, 1), {} } }, [this, &c] (StringArray v) { c.gainDb = jlimit (-24.0f, 12.0f, v[0].replaceCharacter (',', '.').getFloatValue()); app.changed (false); });
            else if (r == 3) chooseClip (row, colI);
            else if (r == 4) { c = {}; app.changed (true); }
            repaint();
        });
    }
    void sceneMenu (int row)
    {
        PopupMenu m;
        m.addItem (1, U ("Editar cena\xe2\x80\xa6")); m.addItem (2, "Duplicar"); m.addItem (3, "Mover para cima", row > 0); m.addItem (4, "Mover para baixo", row + 1 < (int) app.song().scenes.size());
        m.addSeparator(); m.addItem (5, "Excluir cena");
        m.showMenuAsync ({}, [this, row] (int r)
        {
            auto& s = app.song(); if (row >= (int) s.scenes.size() || r == 0) return;
            if (r == 1)
            {
                auto& sc = s.scenes[(size_t) row];
                const int lang = app.engine.project.voiceLang;
                StringArray cues { "Nenhuma" };
                for (int c = 0; c < bt::numCues(); ++c) cues.add (bt::cueLabel (c, lang));
                const int curCue = bt::cueIndex (sc.cue);
                prompt ("Cena", { { "Nome", sc.name, {} }, { U ("Dura\xc3\xa7\xc3\xa3o (compassos)"), String (sc.bars), {} },
                                  { U ("Ao terminar a dura\xc3\xa7\xc3\xa3o (a\xc3\xa7\xc3\xa3o de seguimento)"), followNames()[sc.follow], followNames() },
                                  { "Guia de voz ao chamar a cena", curCue < 0 ? String ("Nenhuma") : bt::cueLabel (curCue, lang), cues } },
                        [this, row, cues] (StringArray v)
                        {
                            auto& s2 = app.song(); if (row >= (int) s2.scenes.size()) return;
                            auto& sc2 = s2.scenes[(size_t) row];
                            sc2.name = v[0]; sc2.bars = jlimit (1, 999, v[1].getIntValue()); sc2.follow = jmax (0, followNames().indexOf (v[2]));
                            sc2.cue = bt::cueId (cues.indexOf (v[3]) - 1);
                            app.changed (false); repaint();
                        });
                return;
            }
            if (r == 2) { s.scenes.insert (s.scenes.begin() + row + 1, s.scenes[(size_t) row]); s.clips.insert (s.clips.begin() + row + 1, s.clips[(size_t) row]); }
            else if (r == 3) { std::swap (s.scenes[(size_t) row], s.scenes[(size_t) row - 1]); std::swap (s.clips[(size_t) row], s.clips[(size_t) row - 1]); }
            else if (r == 4) { std::swap (s.scenes[(size_t) row], s.scenes[(size_t) row + 1]); std::swap (s.clips[(size_t) row], s.clips[(size_t) row + 1]); }
            else if (r == 5) { s.scenes.erase (s.scenes.begin() + row); s.clips.erase (s.clips.begin() + row); }
            app.changed (true); if (app.refreshAll) app.refreshAll();
        });
    }
    void trackMenu (int t)
    {
        PopupMenu m;
        m.addItem (1, U ("Renomear\xe2\x80\xa6")); m.addItem (2, U ("Trilha-guia (vai para o canal L no celular)"), true, app.song().tracks[(size_t) t].isCue);
        m.addItem (3, "Mover para a esquerda", t > 0); m.addItem (4, "Mover para a direita", t + 1 < (int) app.song().tracks.size());
        m.addSeparator(); m.addItem (5, "Excluir trilha");
        m.showMenuAsync ({}, [this, t] (int r)
        {
            auto& s = app.song(); if (t >= (int) s.tracks.size() || r == 0) return;
            auto swapT = [&s] (int a, int b) { std::swap (s.tracks[(size_t) a], s.tracks[(size_t) b]); for (auto& row : s.clips) std::swap (row[(size_t) a], row[(size_t) b]); };
            if (r == 1) { prompt ("Nome da trilha", { { "Nome", s.tracks[(size_t) t].name, {} } }, [this, t] (StringArray v) { auto& s2 = app.song(); if (t < (int) s2.tracks.size()) { s2.tracks[(size_t) t].name = v[0]; app.dirty = true; if (app.refreshAll) app.refreshAll(); } }); return; }
            if (r == 2) { s.tracks[(size_t) t].isCue = ! s.tracks[(size_t) t].isCue; app.changed (false); repaint(); return; }
            if (r == 3) swapT (t, t - 1); else if (r == 4) swapT (t, t + 1);
            else if (r == 5) { s.tracks.erase (s.tracks.begin() + t); for (auto& row : s.clips) row.erase (row.begin() + t); }
            app.changed (true); if (app.refreshAll) app.refreshAll();
        });
    }
    App& app;
    std::unique_ptr<FileChooser> chooser;
};

//======================================================================================
class SetlistPanel : public Component, private ListBoxModel
{
public:
    explicit SetlistPanel (App& a) : app (a)
    {
        list.setModel (this); list.setRowHeight (38); addAndMakeVisible (list);
        for (auto* b : { &add, &dup, &del, &up, &down }) addAndMakeVisible (*b);
        add.setTooltip (U ("Nova m\xc3\xbasica")); dup.setTooltip (U ("Duplicar m\xc3\xbasica")); del.setTooltip (U ("Excluir m\xc3\xbasica")); up.setTooltip ("Subir na setlist"); down.setTooltip ("Descer na setlist");
        auto& songs = app.engine.project.songs;
        add.onClick = [this, &songs] { bt::Song s; s.name = U ("M\xc3\xbasica ") + String ((int) songs.size() + 1); songs.push_back (s); select ((int) songs.size() - 1); };
        dup.onClick = [this, &songs] { const int i = app.engine.songIndex; auto c = songs[(size_t) i]; c.name << U (" (c\xc3\xb3pia)"); songs.insert (songs.begin() + i + 1, c); select (i + 1); };
        del.onClick = [this, &songs]
        {
            if (songs.size() <= 1) return;
            confirm (U ("Excluir m\xc3\xbasica"), U ("Excluir \"") + app.song().name + U ("\" da setlist?"),
                     [this, &songs] { const int i = app.engine.songIndex; songs.erase (songs.begin() + i); select (jmin (i, (int) songs.size() - 1)); });
        };
        up.onClick = [this, &songs] { const int i = app.engine.songIndex; if (i > 0) { std::swap (songs[(size_t) i], songs[(size_t) i - 1]); select (i - 1); } };
        down.onClick = [this, &songs] { const int i = app.engine.songIndex; if (i + 1 < (int) songs.size()) { std::swap (songs[(size_t) i], songs[(size_t) i + 1]); select (i + 1); } };
    }
    void select (int i) { app.dirty = true; app.engine.selectSong (i); if (app.refreshAll) app.refreshAll(); }
    void refresh() { list.updateContent(); list.selectRow (app.engine.songIndex, false, true); list.repaint(); }
    void resized() override
    {
        auto r = getLocalBounds().reduced (6); r.removeFromTop (26);
        auto row = r.removeFromBottom (34);
        for (auto* b : { &add, &dup, &del, &up, &down }) { b->setBounds (row.removeFromLeft (row.getHeight() + 2).reduced (1)); }
        r.removeFromBottom (4); list.setBounds (r);
    }
    void paint (Graphics& g) override
    {
        g.fillAll (col::panel); g.setColour (col::dim); g.setFont (FontOptions (12.0f, Font::bold));
        g.drawText ("SETLIST", 12, 6, getWidth(), 20, Justification::centredLeft);
    }
private:
    int getNumRows() override { return (int) app.engine.project.songs.size(); }
    void paintListBoxItem (int row, Graphics& g, int w, int h, bool) override
    {
        auto& songs = app.engine.project.songs; if (row < 0 || row >= (int) songs.size()) return;
        const bool cur = row == app.engine.songIndex;
        auto& sg = songs[(size_t) row];
        if (cur) { g.setColour (col::raised); g.fillRoundedRectangle (2.0f, 2.0f, w - 4.0f, h - 4.0f, 4.0f); g.setColour (col::accent); g.fillRoundedRectangle (2.0f, 6.0f, 3.0f, h - 12.0f, 1.5f); }
        g.setColour (cur ? col::accent : col::dim); g.setFont (FontOptions (12.5f, Font::bold)); g.drawText (String (row + 1), 10, 0, 20, h, Justification::centredLeft);
        const bool hasKey = sg.padKey >= 0;
        const int chipW = hasKey ? 34 : 0;
        g.setColour (cur ? col::text : col::text.withAlpha (0.85f)); g.setFont (FontOptions (14.0f, cur ? Font::bold : Font::plain));
        g.drawFittedText (sg.name, 32, 0, w - 38 - chipW, h, Justification::centredLeft, 1);
        if (hasKey)
        {
            auto chip = Rectangle<float> ((float) w - 38.0f, (h - 20) * 0.5f, 32.0f, 20.0f);
            g.setColour (Colour (0xff0e0f11)); g.fillRoundedRectangle (chip, 3.0f);
            g.setColour (col::accent); g.setFont (FontOptions (12.0f, Font::bold)); g.drawText (bt::keyNames()[sg.padKey], chip, Justification::centred);
        }
    }
    void listBoxItemClicked (int row, const MouseEvent&) override { if (row != app.engine.songIndex) { app.engine.selectSong (row); if (app.refreshAll) app.refreshAll(); } }
    void listBoxItemDoubleClicked (int row, const MouseEvent&) override
    {
        prompt (U ("Nome da m\xc3\xbasica"), { { "Nome", app.engine.project.songs[(size_t) row].name, {} } },
                [this, row] (StringArray v) { auto& songs = app.engine.project.songs; if (row < (int) songs.size()) { songs[(size_t) row].name = v[0]; app.dirty = true; refresh(); } });
    }
    App& app; ListBox list;
    IconButton add { Icon::plus }, dup { Icon::copy }, del { Icon::minus }, up { Icon::up }, down { Icon::down };
};

//======================================================================================
class MainComponent : public Component, private Timer
{
public:
    explicit MainComponent (App& a) : app (a), session (a), setlist (a), tempo (a), pads (a), click (a),
                                      midi (a.engine, [&a] { a.dirty = true; }, false, 26), midiConnect (a.dm, a.engine)
    {
        setLookAndFeel (&look); LookAndFeel::setDefaultLookAndFeel (&look);
        setWantsKeyboardFocus (true);
        for (Component* c : std::initializer_list<Component*> { &fileB, &optB, &helpB, &playB, &stopB, &clickB, &linkB, &followB, &exportB, &deviceB, &setlist, &viewport, &tabs, &status })
            addAndMakeVisible (c);
        for (auto* m : { &fileB, &optB, &helpB, &deviceB }) { m->setColour (TextButton::buttonColourId, Colours::transparentBlack); m->setColour (TextButton::textColourOffId, col::text); }
        deviceB.setColour (TextButton::textColourOffId, col::dim);
        deviceB.setTooltip (U ("Dispositivo de \xc3\xa1udio em uso. Clique para escolher driver (ASIO), interface, sa\xc3\xad" "das, taxa e buffer."));
        playB.colour = col::play; stopB.colour = col::stop; clickB.colour = col::accent;
        playB.setTooltip (U ("Tocar (barra de espa\xc3\xa7o)")); stopB.setTooltip ("Parar"); clickB.setTooltip (U ("Metr\xc3\xb4nomo ligado/desligado"));
        linkB.setTooltip (U ("Ableton Link: sincroniza andamento e play/stop com outros aparelhos na mesma rede"));
        followB.setTooltip (U ("Seguir: este computador obedece o andamento do Link (o celular dita). Desligado: este computador dita."));
        exportB.setTooltip (U ("Empacotar a setlist e enviar para o MDS no celular"));
        linkB.setClickingTogglesState (true); followB.setClickingTogglesState (true);
        linkB.setColour (TextButton::buttonOnColourId, col::link); followB.setColour (TextButton::buttonOnColourId, col::link);
        addAndMakeVisible (padB);
        padB.setClickingTogglesState (true); padB.setColour (TextButton::buttonOnColourId, col::link);
        padB.setTooltip (U ("Liga/desliga o pad no tom da m\xc3\xbasica (tecla P)"));
        padB.onClick = [this] { app.engine.setAutoPad (padB.getToggleState()); pads.refresh(); };
        playB.onClick = [this] { app.engine.play(); };
        stopB.onClick = [this] { app.engine.stop(); };
        clickB.onClick = [this] { app.engine.project.clickOn = ! app.engine.project.clickOn; app.changed (false); };
        linkB.onClick = [this] { app.engine.setLinkEnabled (linkB.getToggleState()); };
        followB.onClick = [this] { app.engine.setLinkFollow (followB.getToggleState()); };
        deviceB.onClick = [this] { showAudioSettings(); };
        exportB.onClick = [this] { exportMenu(); };
        fileB.onClick = [this] { fileMenu(); };
        optB.onClick = [this] { optionsMenu(); };
        helpB.onClick = [this] { about(); };
        status.setColour (Label::textColourId, col::dim); status.setJustificationType (Justification::centredRight);
        status.setFont (FontOptions (12.0f));

        viewport.setViewedComponent (&session, false);
        viewport.setScrollBarsShown (true, true);
        viewport.setScrollBarThickness (10);
        tabs.setTabBarDepth (26);
        tabs.setOutline (0);
        tabs.addTab ("Andamento e click", col::panel, &tempo, false);
        tabs.addTab ("Pads e Auto-PAD", col::panel, &pads, false);
        tabs.addTab ("Sons e voz", col::panel, &click, false);
        tabs.addTab ("MIDI", col::panel, &midi, false);

        const char* busNames[bt::numBuses] = { "Click", "Subdiv.", "Voz", "Auto-PAD", "One-shots" };
        for (int b = 0; b < bt::numBuses; ++b)
        {
            auto* s = busStrips.add (new Strip (busNames[b], b <= bt::busVoice ? col::accent : col::link));
            addAndMakeVisible (s);
            s->onChange = [this, s, b] { if (building) return; auto& bus = app.engine.project.buses[b]; bus.gainDb = (float) s->fader.getValue(); bus.mute = s->mute.getToggleState(); readOutputs (s->out, bus.outL, bus.outR); app.changed (false); };
        }
        app.refreshAll = [this] { rebuild(); };
        app.engine.onUiAction = [this] (int action, int index, float v) { uiAction (action, index, v); };
        rebuild();
        startTimerHz (30);
        setSize (1360, 820);
    }
    ~MainComponent() override { app.refreshAll = nullptr; app.engine.onUiAction = nullptr; LookAndFeel::setDefaultLookAndFeel (nullptr); setLookAndFeel (nullptr); }

    void rebuild()
    {
        building = true;
        auto& s = app.song(); auto& e = app.engine;
        const int nOut = jmax (2, e.numOutputs.load());
        trackStrips.clear();
        for (int t = 0; t < (int) s.tracks.size(); ++t)
        {
            auto& tr = s.tracks[(size_t) t];
            auto* st = trackStrips.add (new Strip (tr.name, SessionView::trackColour (s, t)));
            addAndMakeVisible (st);
            st->fader.setValue (tr.gainDb, dontSendNotification); st->mute.setToggleState (tr.mute, dontSendNotification);
            fillOutputs (st->out, nOut, tr.outL, tr.outR);
            st->onChange = [this, st, t] { if (building) return; auto& s2 = app.song(); if (t >= (int) s2.tracks.size()) return; auto& x = s2.tracks[(size_t) t]; x.gainDb = (float) st->fader.getValue(); x.mute = st->mute.getToggleState(); readOutputs (st->out, x.outL, x.outR); app.changed (false); };
        }
        for (int b = 0; b < bt::numBuses; ++b)
        {
            auto& bus = e.project.buses[b]; auto* st = busStrips[b];
            st->fader.setValue (bus.gainDb, dontSendNotification); st->mute.setToggleState (bus.mute, dontSendNotification);
            fillOutputs (st->out, nOut, bus.outL, bus.outR);
        }
        setlist.refresh(); tempo.toControls(); pads.refresh(); click.refresh(); midi.refresh();
        building = false; shownOuts = nOut;
        resized(); repaint();
    }

    static constexpr int menuH = 26, topH = 58, statusH = 26, busW = 84;

    void resized() override
    {
        auto r = getLocalBounds();
        auto menu = r.removeFromTop (menuH).reduced (8, 2);
        logoArea = menu.removeFromLeft (78); menu.removeFromLeft (10);
        fileB.setBounds (menu.removeFromLeft (70)); optB.setBounds (menu.removeFromLeft (70)); helpB.setBounds (menu.removeFromLeft (56));
        auto top = r.removeFromTop (topH).reduced (10, 8);
        playB.setBounds (top.removeFromLeft (48)); top.removeFromLeft (4); stopB.setBounds (top.removeFromLeft (48)); top.removeFromLeft (10);
        clickB.setBounds (top.removeFromLeft (44)); top.removeFromLeft (14);
        exportB.setBounds (top.removeFromRight (176)); top.removeFromRight (14);
        followB.setBounds (top.removeFromRight (66)); top.removeFromRight (4); linkB.setBounds (top.removeFromRight (70)); top.removeFromRight (14);
        display = top.removeFromLeft (jmin (780, top.getWidth()));

        auto st = r.removeFromBottom (statusH);
        deviceB.setBounds (st.removeFromLeft (jmin (600, st.getWidth() * 2 / 3)).reduced (4, 2));
        status.setBounds (st.reduced (6, 0));

        const int h = getHeight();
        tabs.setBounds (r.removeFromBottom (jlimit (186, 250, (int) (h * 0.29f))));
        setlist.setBounds (r.removeFromLeft (184));
        const int mixH = jlimit (150, 212, (int) (h * 0.25f));
        auto buses = r.removeFromRight (bt::numBuses * busW + 1);
        padCard = buses.removeFromTop (104).reduced (0, 0);
        busHeader = buses.removeFromTop (22);
        { auto in = padCard.reduced (10, 8); in.removeFromTop (16); padB.setBounds (in.removeFromTop (34)); in.removeFromTop (6); padKeyRect = in.removeFromTop (30); }
        for (auto* s : busStrips) s->setBounds (buses.removeFromLeft (busW));
        mixArea = r.removeFromBottom (mixH);
        viewport.setBounds (r);
        session.setSize (jmax (session.idealWidth(), viewport.getWidth() - 12), jmax (session.idealHeight(), viewport.getHeight() - 12));
        layoutStrips();
    }
    void layoutStrips()
    {
        const int x0 = viewport.getX() + SessionView::sceneW - viewport.getViewPositionX();
        for (int t = 0; t < trackStrips.size(); ++t)
        {
            auto b = Rectangle<int> (x0 + t * SessionView::colW, mixArea.getY(), SessionView::colW, mixArea.getHeight());
            trackStrips[t]->setBounds (b);
            trackStrips[t]->setVisible (b.getX() >= viewport.getX() + SessionView::sceneW - 2 && b.getRight() <= viewport.getRight() + 2);
        }
    }

    void paint (Graphics& g) override
    {
        g.fillAll (col::bg);
        const Colour deep (0xff0e0f11);
        g.setColour (deep); g.fillRect (0, 0, getWidth(), menuH);
        g.setColour (col::panel); g.fillRect (0, menuH, getWidth(), topH);
        g.setColour (col::line); g.fillRect (0, menuH + topH - 1, getWidth(), 1);
        g.setColour (col::panel); g.fillRect (0, getHeight() - statusH, getWidth(), statusH);
        g.setColour (deep); g.fillRect (0, getHeight() - statusH, getWidth(), 1);

        auto lg = logoArea;
        drawLogo (g, lg.removeFromLeft (lg.getHeight()).toFloat());
        g.setColour (col::text); g.setFont (FontOptions (14.0f, Font::bold)); g.drawText ("MDS", lg.withTrimmedLeft (6), Justification::centredLeft);

        // visor de transporte
        auto d = display;
        g.setColour (deep); g.fillRoundedRectangle (d.toFloat(), radius + 1.0f);
        g.setColour (col::line); g.drawRoundedRectangle (d.toFloat().reduced (0.5f), radius + 1.0f, 1.0f);
        auto& e = app.engine;
        const bool playing = e.playing.load(); const int bar = e.uiBar.load();
        auto cellD = [&] (int w, const String& label, const String& value, Colour c, float size, bool mono)
        {
            auto x = d.removeFromLeft (w);
            g.setColour (col::dim); g.setFont (FontOptions (9.5f, Font::bold)); g.drawText (label, x.removeFromTop (16).reduced (10, 0).withTrimmedTop (3), Justification::bottomLeft);
            g.setColour (c);
            g.setFont (mono ? FontOptions (Font::getDefaultMonospacedFontName(), size, Font::bold) : FontOptions (size, Font::bold));
            g.drawFittedText (value, x.reduced (10, 0), Justification::centredLeft, 1);
            g.setColour (col::line); g.fillRect (x.getRight() - 1, display.getY() + 7, 1, display.getHeight() - 14);
        };
        auto& sg = app.song();
        const int fixedW = 60 + 86 + 72 + 92;
        const int sceneCellW = display.getWidth() > 640 ? 130 : 0;
        const int musicW = jlimit (130, 280, display.getWidth() - fixedW - sceneCellW - 130);
        cellD (musicW, U ("M\xc3\x9aSICA"), sg.name, col::text, 15.0f, false);
        tomRect = d.removeFromLeft (0); { auto t = d; tomRect = t.removeFromLeft (60); }
        cellD (60, "TOM", sg.padKey >= 0 ? bt::keyNames()[sg.padKey] : U ("\xe2\x80\x94"), sg.padKey >= 0 ? col::accent : col::dim, 18.0f, true);
        { auto t = tomRect; const float cx = (float) t.getRight() - 12.0f, cy = (float) t.getCentreY() + 5.0f; Path ch; ch.startNewSubPath (cx - 3.5f, cy - 1.5f); ch.lineTo (cx, cy + 2.0f); ch.lineTo (cx + 3.5f, cy - 1.5f);
          g.setColour (col::dim); g.strokePath (ch, PathStrokeType (1.5f, PathStrokeType::curved, PathStrokeType::rounded)); }
        cellD (86, "BPM", String (e.uiBpm.load(), 1), col::accent, 18.0f, true);
        cellD (72, U ("F\xc3\x93RMULA"), String (e.uiNum.load()) + "/" + String (e.uiDen.load()), col::text, 18.0f, true);
        cellD (92, "COMPASSO", playing ? (bar < 0 ? "-" + String (-bar) : String (bar + 1)) + "." + String (e.uiBeatInBar.load() + 1) : U ("\xe2\x80\x94"), bar < 0 && playing ? col::queued : col::text, 18.0f, true);
        if (sceneCellW > 0)
        {
            const int sc = e.uiScene.load();
            cellD (sceneCellW, "CENA", (playing && sc >= 0 && sc < (int) sg.scenes.size()) ? sg.scenes[(size_t) sc].name : U ("\xe2\x80\x94"), col::text, 15.0f, false);
        }
        if (d.getWidth() > 40)
        {
            const int num = jlimit (1, 16, e.uiNum.load());
            const float lw = jmin (14.0f, (float) (d.getWidth() - 20) / (float) num);
            for (int i = 0; i < num; ++i)
            {
                auto led = Rectangle<float> ((float) d.getX() + 10 + i * lw, (float) d.getCentreY() - 5, jmax (3.0f, lw - 3.0f), 10.0f);
                const bool on = playing && i == e.uiBeatInBar.load();
                g.setColour (on ? (i == 0 ? col::accent : col::play) : col::line); g.fillRoundedRectangle (led, 2.0f);
            }
        }

        // rotulos das areas de mixer
        g.setColour (col::panel); g.fillRect (mixArea.withWidth (SessionView::sceneW - 1));
        g.setColour (col::dim); g.setFont (FontOptions (10.5f, Font::bold));
        g.drawText ("MIXER DAS TRILHAS", mixArea.getX() + 8, mixArea.getY() + 6, 160, 14, Justification::left);
        g.setFont (FontOptions (11.0f));
        g.drawFittedText (U ("Volume, mute e sa\xc3\xad" "da f\xc3\xadsica de cada trilha.\n\nArraste arquivos de \xc3\xa1udio para a grade para criar clipes; bot\xc3\xa3o direito abre as op\xc3\xa7\xc3\xb5" "es."),
                          mixArea.getX() + 8, mixArea.getY() + 26, SessionView::sceneW - 18, mixArea.getHeight() - 30, Justification::topLeft, 8);
        g.setColour (col::panel); g.fillRect (padCard); g.fillRect (busHeader);
        g.setColour (col::line); g.fillRect (padCard.getX(), padCard.getBottom() - 1, padCard.getWidth(), 1);
        g.setColour (col::dim); g.setFont (FontOptions (10.5f, Font::bold));
        g.drawText ("AUTO-PAD", padCard.getX() + 10, padCard.getY() + 8, 120, 16, Justification::centredLeft);
        {
            g.setColour (Colour (0xff0e0f11)); g.fillRoundedRectangle (padKeyRect.toFloat(), radius);
            g.setColour (col::line); g.drawRoundedRectangle (padKeyRect.toFloat().reduced (0.5f), radius, 1.0f);
            g.setColour (col::dim); g.setFont (FontOptions (10.0f, Font::bold)); g.drawText ("TOM", padKeyRect.reduced (10, 0), Justification::centredLeft);
            const int k = app.song().padKey;
            g.setColour (k >= 0 ? col::accent : col::dim); g.setFont (FontOptions (Font::getDefaultMonospacedFontName(), 16.0f, Font::bold));
            g.drawText (k >= 0 ? bt::keyNames()[k] : U ("\xe2\x80\x94"), padKeyRect.reduced (10, 0), Justification::centred);
            const float cx = (float) padKeyRect.getRight() - 14.0f, cy = (float) padKeyRect.getCentreY();
            Path ch; ch.startNewSubPath (cx - 4.0f, cy - 2.0f); ch.lineTo (cx, cy + 2.5f); ch.lineTo (cx + 4.0f, cy - 2.0f);
            g.setColour (col::dim); g.strokePath (ch, PathStrokeType (1.6f, PathStrokeType::curved, PathStrokeType::rounded));
        }
        g.setColour (col::dim); g.setFont (FontOptions (10.5f, Font::bold));
        g.drawText (U ("CLICK, VOZ E EFEITOS"), busStrips[0]->getX() + 10, busStrips[0]->getY() - 22, 300, 22, Justification::centredLeft);
        g.setColour (col::line); g.fillRect (busStrips[0]->getX() - 1, viewport.getY(), 1, busStrips[0]->getBottom() - viewport.getY());

        {
            auto db = deviceB.getBounds().reduced (6, 0);
            g.setColour (hasDevice ? col::play : col::stop); g.fillEllipse (Rectangle<float> (8, 8).withCentre ({ (float) db.getX() + 6.0f, (float) db.getCentreY() }));
            g.setColour (hasDevice ? col::dim : col::stop); g.setFont (FontOptions (12.0f));
            g.drawText (deviceText, db.withTrimmedLeft (18), Justification::centredLeft);
        }
    }

    void mouseDown (const MouseEvent& ev) override
    {
        if (tomRect.contains (ev.getPosition()) || padKeyRect.contains (ev.getPosition())) { keyMenu(); return; }
        grabKeyboardFocus();
    }
    void keyMenu()
    {
        PopupMenu m;
        m.addSectionHeader (U ("Tom da m\xc3\xbasica (o Auto-PAD acompanha)"));
        const int cur = app.song().padKey;
        m.addItem (1, U ("\xe2\x80\x94 sem tom"), true, cur < 0);
        for (int i = 0; i < 12; ++i) m.addItem (i + 2, bt::keyNames()[i], true, cur == i);
        m.showMenuAsync (PopupMenu::Options().withTargetScreenArea (localAreaToGlobal (tomRect.isEmpty() ? padKeyRect : tomRect)), [this] (int r)
        {
            if (r == 0) return;
            app.engine.setPadKey (r - 2); app.dirty = true; pads.refresh(); setlist.refresh(); repaint();
        });
    }

    bool keyPressed (const KeyPress& k) override
    {
        if (k == KeyPress::spaceKey) { app.engine.togglePlay(); return true; }
        if (! k.getModifiers().isAnyModifierKeyDown())
        {
            const juce_wchar ch = k.getTextCharacter();
            if (ch >= '1' && ch <= '9')   // 1-9 selecionam a musica da setlist (nao tocam)
            {
                const int i = (int) (ch - '1');
                if (i < (int) app.engine.project.songs.size() && i != app.engine.songIndex) { app.engine.selectSong (i); if (app.refreshAll) app.refreshAll(); }
                return true;
            }
            if (ch == 'p' || ch == 'P') { app.engine.setAutoPad (! app.engine.autoPad.load()); pads.refresh(); return true; }
        }
        return false;
    }

    bool save (bool as)
    {
        if (as || app.projectFile == File())
        {
            chooser.reset (new FileChooser ("Salvar setlist", app.projectFile, "*.mds"));
            chooser->launchAsync (FileBrowserComponent::saveMode | FileBrowserComponent::canSelectFiles | FileBrowserComponent::warnAboutOverwriting, [this] (const FileChooser& fc)
            {
                auto f = fc.getResult(); if (f == File()) return;
                app.projectFile = f.withFileExtension ("mds"); save (false);
            });
            return false;
        }
        app.engine.project.name = app.projectFile.getFileNameWithoutExtension();
        if (app.engine.project.save (app.projectFile)) { app.dirty = false; setStatus ("Salvo: " + app.projectFile.getFileName()); return true; }
        message ("Erro", U ("N\xc3\xa3o foi poss\xc3\xadvel salvar o arquivo."));
        return false;
    }
    void open (const File& f)
    {
        bt::Project p;
        if (! bt::Project::load (f, p)) { message ("Erro", U ("N\xc3\xa3o foi poss\xc3\xadvel abrir ") + f.getFileName()); return; }
        app.engine.setProject (p); app.projectFile = f; app.dirty = false; rebuild();
        setStatus ("Aberto: " + f.getFileName());
    }
    void setStatus (const String& s) { status.setText (s, dontSendNotification); }

private:
    void timerCallback() override
    {
        auto& e = app.engine;
        playB.lit = e.playing.load(); clickB.lit = e.project.clickOn;
        if (padB.getToggleState() != e.autoPad.load()) padB.setToggleState (e.autoPad.load(), dontSendNotification);
        playB.repaint(); clickB.repaint();
        linkB.setButtonText (e.isLinkEnabled() ? "Link " + String (e.linkPeers()) : "Link");
        repaint (display); session.repaint();
        if (++tickCount % 20 == 0)
        {
            String d = U ("Sem dispositivo de \xc3\xa1udio \xe2\x80\x94 clique para configurar");
            if (auto* dev = app.dm.getCurrentAudioDevice())
            {
                const double sr = dev->getCurrentSampleRate(); const int bs = dev->getCurrentBufferSizeSamples();
                d = dev->getTypeName() + U ("  \xc2\xb7  ") + dev->getName() + U ("  \xc2\xb7  ") + String (roundToInt (sr)) + U (" Hz  \xc2\xb7  ") + String (bs) + " amostras (" + String (1000.0 * bs / jmax (1.0, sr), 1) + U (" ms)  \xc2\xb7  ")
                    + String (dev->getActiveOutputChannels().countNumberOfSetBits()) + U (" sa\xc3\xad" "das");
            }
            deviceText = d; hasDevice = app.dm.getCurrentAudioDevice() != nullptr;
            repaint (0, getHeight() - statusH, getWidth(), statusH);
        }
        for (int t = 0; t < trackStrips.size() && t < 64; ++t) trackStrips[t]->setPeak (e.uiTrackPeak[t].exchange (0.0f));
        for (int b = 0; b < bt::numBuses; ++b) busStrips[b]->setPeak (e.uiBusPeak[b].exchange (0.0f));
        layoutStrips();
        pads.tick();
        tempo.setPlayhead (e.playing.load() ? jmax (0.0, (double) e.uiBar.load() + (double) e.uiBeatInBar.load() / jmax (1, e.uiNum.load())) : 0.0);
        if (e.numOutputs.load() != shownOuts) rebuild();
        if (auto* w = dynamic_cast<DocumentWindow*> (getTopLevelComponent()))
            w->setName ("MDS - " + (app.projectFile == File() ? U ("setlist sem t\xc3\xadtulo") : app.projectFile.getFileNameWithoutExtension()) + (app.dirty ? " *" : ""));
    }

    void uiAction (int action, int index, float v)
    {
        auto& e = app.engine; auto& p = e.project;
        if (action == bt::actNextSong || action == bt::actPrevSong)
        {
            const int i = jlimit (0, (int) p.songs.size() - 1, e.songIndex + (action == bt::actNextSong ? 1 : -1));
            if (i != e.songIndex) { e.selectSong (i); rebuild(); }
        }
        else if (action == bt::actClick) { p.clickOn = ! p.clickOn; app.changed (false); }
        else if (action == bt::actBusFader && index < bt::numBuses) busStrips[index]->fader.setFromNormalised (v);
        else if (action == bt::actTrackFader && index < trackStrips.size()) trackStrips[index]->fader.setFromNormalised (v);
    }

    void fileMenu()
    {
        PopupMenu m;
        m.addItem (1, "Nova setlist"); m.addItem (2, U ("Abrir\xe2\x80\xa6")); m.addItem (3, "Salvar"); m.addItem (4, U ("Salvar como\xe2\x80\xa6"));
        m.addSeparator(); m.addItem (5, U ("Importar stems (multitrack)\xe2\x80\xa6"));
        m.addItem (7, U ("Exportar para o celular\xe2\x80\xa6"));
        m.addSeparator(); m.addItem (8, "Sair");
        m.showMenuAsync (PopupMenu::Options().withTargetComponent (fileB), [this] (int r)
        {
            if (r == 1) { auto go = [this] { app.engine.setProject (bt::Project()); app.projectFile = File(); app.dirty = false; rebuild(); };
                          if (app.dirty) confirm ("Nova setlist", U ("Descartar as altera\xc3\xa7\xc3\xb5" "es n\xc3\xa3o salvas?"), go); else go(); }
            else if (r == 2)
            {
                chooser.reset (new FileChooser ("Abrir setlist", {}, "*.mds;*.batuta"));
                chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [this] (const FileChooser& fc) { if (fc.getResult().existsAsFile()) open (fc.getResult()); });
            }
            else if (r == 3) save (false);
            else if (r == 4) save (true);
            else if (r == 5)
            {
                chooser.reset (new FileChooser (U ("Escolha todos os stems da m\xc3\xbasica"), {}, audioWildcard));
                chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles | FileBrowserComponent::canSelectMultipleItems, [this] (const FileChooser& fc)
                {
                    StringArray files; for (auto& f : fc.getResults()) files.add (f.getFullPathName());
                    if (files.isEmpty()) return;
                    const int row = (int) app.song().scenes.size();   // cria uma cena nova com uma trilha por arquivo
                    session.filesDropped (files, SessionView::sceneW + 1, SessionView::headH + row * SessionView::rowH + 1);
                });
            }
            else if (r == 7) exportMenu();
            else if (r == 8) JUCEApplication::getInstance()->systemRequestedQuit();
        });
    }
    void optionsMenu()
    {
        auto& e = app.engine;
        PopupMenu m;
        m.addItem (1, U ("\xc3\x81udio e MIDI\xe2\x80\xa6  (driver, interface, sa\xc3\xad" "das, buffer)"));
        m.addSeparator();
        m.addItem (2, U ("Metr\xc3\xb4nomo ligado"), true, e.project.clickOn);
        m.addItem (3, "Ableton Link", true, e.isLinkEnabled());
        m.addItem (4, "Seguir o andamento do Link", true, e.linkFollow.load());
        m.showMenuAsync (PopupMenu::Options().withTargetComponent (optB), [this] (int r)
        {
            auto& e2 = app.engine;
            if (r == 1) showAudioSettings();
            else if (r == 2) { e2.project.clickOn = ! e2.project.clickOn; app.changed (false); }
            else if (r == 3) { e2.setLinkEnabled (! e2.isLinkEnabled()); linkB.setToggleState (e2.isLinkEnabled(), dontSendNotification); }
            else if (r == 4) { e2.setLinkFollow (! e2.linkFollow.load()); followB.setToggleState (e2.linkFollow.load(), dontSendNotification); }
        });
    }
    void about()
    {
        message ("MDS - Musical Direction Studio 0.2", U ("DAW de dire\xc3\xa7\xc3\xa3o musical.\nSoftware livre (GPLv3). Usa JUCE, Ableton Link e, no Windows, o ASIO SDK da Steinberg.\nASIO \xc3\xa9 marca registrada da Steinberg Media Technologies GmbH."));
    }

    void showAudioSettings()
    {
        auto* sel = new AudioDeviceSelectorComponent (app.dm, 0, 0, 2, 64, true, false, false, false);
        sel->setSize (560, 520);
        DialogWindow::LaunchOptions o;
        o.content.setOwned (sel); o.dialogTitle = U ("\xc3\x81udio e MIDI"); o.dialogBackgroundColour = col::panel;
        o.escapeKeyTriggersCloseButton = true; o.useNativeTitleBar = true; o.resizable = false;
        o.launchAsync();
    }

    void exportMenu()
    {
        PopupMenu m;
        m.addItem (1, U ("Salvar pacote em arquivo\xe2\x80\xa6 (para pendrive, Drive, Dropbox)")); m.addItem (2, U ("Enviar por Wi-Fi para o celular\xe2\x80\xa6"));
        m.showMenuAsync (PopupMenu::Options().withTargetComponent (exportB), [this] (int r)
        {
            if (r == 1)
            {
                chooser.reset (new FileChooser ("Salvar pacote para o celular", File::getSpecialLocation (File::userDocumentsDirectory).getChildFile (app.engine.project.name + ".mdspack"), "*.mdspack"));
                chooser->launchAsync (FileBrowserComponent::saveMode | FileBrowserComponent::canSelectFiles | FileBrowserComponent::warnAboutOverwriting, [this] (const FileChooser& fc)
                {
                    if (fc.getResult() != File()) runExport (fc.getResult().withFileExtension ("mdspack"), {});
                });
            }
            else if (r == 2)
            {
                setStatus (U ("Procurando celulares na rede\xe2\x80\xa6"));
                Component::SafePointer<MainComponent> safe (this);
                Thread::launch ([safe]
                {
                    auto peers = bt::discoverPeers();
                    MessageManager::callAsync ([safe, peers] { if (safe != nullptr) safe->choosePeer (peers); });
                });
            }
        });
    }
    void choosePeer (std::vector<bt::Peer> peers)
    {
        setStatus (peers.empty() ? "Nenhum celular encontrado" : String ((int) peers.size()) + " celular(es) encontrado(s)");
        PopupMenu m;
        for (size_t i = 0; i < peers.size(); ++i) m.addItem (10 + (int) i, peers[i].name + "  (" + peers[i].ip + ")");
        if (! peers.empty()) m.addSeparator();
        m.addItem (1, U ("Digitar o IP do celular\xe2\x80\xa6"));
        m.showMenuAsync (PopupMenu::Options().withTargetComponent (exportB), [this, peers] (int r)
        {
            auto tmp = File::getSpecialLocation (File::tempDirectory).getChildFile (File::createLegalFileName (app.engine.project.name) + ".mdspack");
            if (r >= 10) runExport (tmp, peers[(size_t) (r - 10)].ip);
            else if (r == 1) prompt ("IP do celular", { { U ("Endere\xc3\xa7o mostrado em Ajustes no app do celular"), "192.168.", {} } }, [this, tmp] (StringArray v) { runExport (tmp, v[0].trim()); });
        });
    }
    void runExport (File dest, String ip)
    {
        if (exporting) return;
        exporting = true; exportB.setEnabled (false);
        auto project = app.engine.project;
        Component::SafePointer<MainComponent> safe (this);
        Thread::launch ([safe, project, dest, ip]
        {
            auto say = [safe] (String s) { MessageManager::callAsync ([safe, s] { if (safe != nullptr) safe->setStatus (s); }); };
            auto res = bt::exportPack (project, dest, [say] (float p, String s) { say (String ((int) (p * 100)) + "%  " + s); });
            if (res.ok && ip.isNotEmpty())
            {
                res = bt::sendPack (ip, dest, [say] (float p) { say ("Enviando " + String ((int) (p * 100)) + "%"); });
                dest.deleteFile();
            }
            MessageManager::callAsync ([safe, res, ip, dest]
            {
                if (safe == nullptr) return;
                safe->exporting = false; safe->exportB.setEnabled (true);
                if (res.ok) { safe->setStatus (ip.isNotEmpty() ? "Enviado para " + ip : "Pacote salvo: " + dest.getFileName()); }
                else { safe->setStatus ("Falha ao exportar"); message ("Exportar para o celular", res.message); }
            });
        });
    }

    App& app; Look look; TooltipWindow tooltips { this, 600 };
    SessionView session; SetlistPanel setlist; Viewport viewport;
    TempoEditor tempo; PadsPanel pads; ClickPanel click; MidiPanel midi; MidiAutoConnect midiConnect;
    TabbedComponent tabs { TabbedButtonBar::TabsAtTop };
    OwnedArray<Strip> trackStrips, busStrips;
    TextButton fileB { "Arquivo" }, optB { U ("Op\xc3\xa7\xc3\xb5" "es") }, helpB { "Ajuda" }, linkB { "Link" }, followB { "Seguir" }, deviceB { "" };
    IconButton playB { Icon::play }, stopB { Icon::stop }, clickB { Icon::metronome }, exportB { Icon::next, "Enviar ao celular" };
    Label status;
    Rectangle<int> display, tomRect, padKeyRect, padCard, mixArea, logoArea, busHeader;
    TextButton padB { "Auto-PAD  (P)" }; int tickCount = 19; String deviceText; bool hasDevice = false;
    std::unique_ptr<FileChooser> chooser;
    bool building = false, exporting = false; int shownOuts = 2;
};

//======================================================================================
class MainWindow : public DocumentWindow
{
public:
    MainWindow (App& a) : DocumentWindow ("MDS", col::bg, DocumentWindow::allButtons), app (a)
    {
        setUsingNativeTitleBar (true);
        main = new MainComponent (a);
        setContentOwned (main, true);
        setResizable (true, true); setResizeLimits (940, 580, 10000, 10000);
        // nunca abrir maior que a tela (em telas pequenas a barra de titulo ficava fora da area visivel)
        auto area = Desktop::getInstance().getDisplays().getPrimaryDisplay()->userArea;
        if (area.getWidth() < 1400 || area.getHeight() < 880) { setBounds (area.reduced (8).withTrimmedTop (28)); setFullScreen (true); }
        else centreWithSize (1360, 820);
        if (auto img = ImageCache::getFromMemory (BinaryData::icon_png, BinaryData::icon_pngSize); img.isValid()) setIcon (img);
        setVisible (true);
    }
    void closeButtonPressed() override
    {
        if (app.dirty) confirm ("Sair", U ("H\xc3\xa1 altera\xc3\xa7\xc3\xb5" "es n\xc3\xa3o salvas. Sair mesmo assim?"), [] { JUCEApplication::getInstance()->quit(); });
        else JUCEApplication::getInstance()->quit();
    }
    MainComponent* main = nullptr;
private:
    App& app;
};

class MDSApp : public JUCEApplication
{
public:
    const String getApplicationName() override { return "MDS"; }
    const String getApplicationVersion() override { return "0.1.0"; }
    bool moreThanOneInstanceAllowed() override { return false; }

    void initialise (const String& cmd) override
    {
        PropertiesFile::Options o; o.applicationName = "MDS"; o.filenameSuffix = ".settings"; o.osxLibrarySubFolder = "Application Support"; o.folderName = "MDS";
        props.setStorageParameters (o);
        app.reset (new App());
        auto saved = props.getUserSettings()->getXmlValue ("audio");
        app->dm.initialise (0, 64, saved.get(), true);
        app->dm.addAudioCallback (&app->engine);
        if (app->dm.getCurrentAudioDevice() == nullptr) { app->engine.prepare (48000.0, 512); fake.reset (new ui::FakeAudio (app->engine)); }
        window.reset (new MainWindow (*app));

        File f (cmd.unquoted());
        if (! f.existsAsFile()) f = File (props.getUserSettings()->getValue ("lastProject"));
        if (f.existsAsFile() && f.hasFileExtension ("mds;batuta")) window->main->open (f);
    }
    void shutdown() override
    {
        if (app != nullptr)
        {
            if (auto xml = app->dm.createStateXml()) props.getUserSettings()->setValue ("audio", xml.get());
            props.getUserSettings()->setValue ("lastProject", app->projectFile.getFullPathName());
            props.saveIfNeeded();
            window = nullptr; fake = nullptr;
            app->dm.removeAudioCallback (&app->engine);
            app->dm.closeAudioDevice();
        }
        app = nullptr;
    }
    void systemRequestedQuit() override { if (window != nullptr) window->closeButtonPressed(); else quit(); }
private:
    ApplicationProperties props;
    std::unique_ptr<App> app;
    std::unique_ptr<MainWindow> window;
    std::unique_ptr<ui::FakeAudio> fake;
};
}

START_JUCE_APPLICATION (desk::MDSApp)
