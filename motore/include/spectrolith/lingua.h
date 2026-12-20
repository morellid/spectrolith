// Lingua dei testi per chi usa lo strumento: inglese, oppure italiano se la
// lingua del sistema è l'italiano. I testi nel codice sono in italiano e fanno
// da chiave; la tabella inglese è in lingua.cpp.
#pragma once

#include <initializer_list>
#include <string>
#include <vector>

namespace ris {

enum class Lingua { Inglese, Italiano };

Lingua lingua();
void impostaLingua(Lingua l);
// "it", "it_IT", "it-IT.UTF-8", "Italian"… danno l'italiano; tutto il resto l'inglese.
Lingua linguaDaCodice(const std::string& codice);
// Dall'ambiente: SPECTROLITH_LINGUA, poi LC_ALL, LC_MESSAGES, LANG. Inglese se non c'è nulla.
Lingua linguaDaAmbiente();

// Il testo nella lingua corrente. Un testo senza traduzione resta in italiano
// e viene annotato per i test (testiSenzaTraduzione).
const std::string& tr(const std::string& italiano);
// Come tr, ma per testi che possono anche essere dati (descrizione di un file
// Scala, «come» di una risoluzione): senza traduzione restano com'erano, senza annotarli.
const std::string& trDato(const std::string& testo);
// Come tr, poi sostituisce ogni "{}" con l'argomento successivo.
std::string trf(const std::string& italiano, std::initializer_list<std::string> argomenti);

std::vector<std::string> testiSenzaTraduzione();
void azzeraTestiSenzaTraduzione();

} // namespace ris
