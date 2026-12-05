/* Atlas "X68000 area notes": what to do in each region of the original game.
 *
 * The X68000 script rarely says where to go next, and the English 0.9b patch
 * makes some directions vaguer. Every note restates something the game's own
 * characters or event scripts establish (checked with
 * x68000/tools/lagoon_script.py: who speaks, which item the script hands
 * over). Notes never claim a direction or an order the game doesn't give.
 * Keep each line within the 47 characters the Atlas page fits. */

static void lagoon_area_notes(int area, const char *lines[4]) {
    static const struct { int first, last; const char *lines[4]; } regions[] = {
        {1, 3, {"Visit the bakery, NW neighbor and diviner.",
                "Mayor's wife, church, then NW neighbor again.",
                "The mayor gives a letter and 350 gold.",
                "Spend it: buy and equip sword, armor, shield."}},
        {4, 7, {"Find hurt Giles deep in the cave; talk to him.",
                "Then return to Atland's diviner for a blade.",
                "Her blade opens Samson's chamber.",
                "Samson: Short sword from level 7, 8 is faster."}},
        {8, 8, {"Elves guard the way into Voloh.",
                "Visit Nassel's family in Atland for bread.",
                "Bring the bread back to the elves.",
                "Hold Sword while approaching enemies."}},
        {9, 9, {"Speak to Mathias and the village elder.",
                "Find Zerah at the back of the village.",
                "Then continue to Philips Castle.",
                "Return here for the Cloak of Transit."}},
        {10, 14, {"Bring the prisoners Voloh's Cloak of Transit.",
                  "Once they're safe, Voloh rewards you.",
                  "Defeat Natela for the Silver sword.",
                  "Natela: Short sword from level 14, or magic."}},
        {15, 21, {"Dig the Moonstone from the dwarf cave wall.",
                  "Take it to Father in Senegul: Chillwind Vase.",
                  "The vase freezes lava that blocks the cave.",
                  "Eardon: Silver sword from L17; fire won't hurt."}},
        {22, 26, {"Popeh is struck by plague. Visit its church.",
                  "Enter the cellar by the window on the right.",
                  "The spirits below give the Deluge Staff.",
                  "Water magic also needs the Deluge Crystal."}},
        {27, 31, {"Free Prince Mark from Siegfrid Castle.",
                  "Mark: a Tempest Crystal crosses the clouds.",
                  "Seek the Tempest Staff and Crystal.",
                  "Duma: Silver sword from level 24."}},
        {32, 37, {"Lilaty's gnomes' Fur Cloak: select it in Items.",
                  "Ring the Angel Bell on the lake shore.",
                  "The nymphs hold the Tempest Staff.",
                  "Thimale: Magic sword L23; orbs resist magic."}},
        {38, 38, {"Zerah holds the Tempest Crystal.",
                  "Mathias arrives to help you face him.",
                  "Equip the Tempest Staff and Crystal.",
                  "Tempest magic carries you through the clouds."}},
        {39, 50, {"Father's Moonblade hilt: its blade is here.",
                  "Leap from the roof to reach the Sanctuary.",
                  "The king's diviner's pearl breaks Thor's ward.",
                  "Thor, U-T, Battler: Moonblade from level 30."}},
    };
    for (size_t i = 0; i < sizeof regions / sizeof *regions; ++i)
        if (area >= regions[i].first && area <= regions[i].last) {
            for (int line = 0; line < 4; ++line) lines[line] = regions[i].lines[line];
            return;
        }
}
