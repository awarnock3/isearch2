/*@@@
File:		language.hxx
Description:	The very common words of some languages, for Iindex -language
@@@*/

#ifndef LANGUAGE_HXX
#define LANGUAGE_HXX

// This file is UTF-8. Only src/index.cxx includes it. English is in sw.hxx.
//
// Searches ignore these words, so a word that is also a word of its own is left
// out, however common it is: French "or" (gold), "son" (sound), "car" (coach)
// and "été" (summer), German "Not" (need) and "Macht" (power), Italian "era"
// (age) and "sei" (six). Single letters and digits are added to every list;
// that covers "l'", "d'" and so on.
static const struct { const char *Code, *Words; } LanguageWords[] = {
  { "de",
    "aber als am an auch auf aus bei beim bin bist da das dass daß dem den der "
    "des dich die dies diese diesem diesen dieser dieses dir du durch ein eine "
    "einem einen einer eines er es euch für hat hatte hatten habe haben ich "
    "ihm ihn ihnen ihr ihre ihrem ihren ihrer ihres im in ins ist kann können "
    "man mich mir mit nach nicht noch nur ob oder sein seine seinem seinen "
    "seiner seines seit sich sie sind so sowie über um und uns unter vom von "
    "vor war waren was wenn werden wie wir wird worden wurde wurden zu zum zur" },
  { "fr",
    "ai au aux avait avaient avec avez avons ce ceci cela ces cet cette ceux "
    "comme dans de des donc dont du elle elles en est et étaient était être "
    "eux il ils je jusqu la le les leur leurs lorsqu lui ma mais me même mes "
    "ne ni nos notre nous on ont ou où par pas pour puisqu qu que qui quoi sa "
    "sans se ses si sont sous sur ta te tes tu un une vos votre vous ça à" },
  { "it",
    "ad agli ai al all alla alle allo anche che chi ci col come con cui da "
    "dagli dai dal dall dalla dalle dallo degli dei del dell della delle dello "
    "di ed essere fra gli ha hanno ho il in io la le lei lo loro lui ma mi ne "
    "negli nei nel nell nella nelle nello noi non od per più quell quella "
    "quelle quelli quello quest questa queste questi questo se si sono su "
    "sugli sui sul sull sulla sulle sullo ti tra tu un una uno vi voi è" },
  { "rm",		// Rumantsch Grischun
    "ad al als as betg ch che cun da dal dals davart ed el ella ellas els en "
    "er èn ha han il ils in ina jau la las lur ma na nus per po pon quel "
    "quella quellas quels quest questa questas quests sa sche sco ses sia sias "
    "sin tar tgi ti tranter tras vegn vegnan vus è" }
};

#endif
