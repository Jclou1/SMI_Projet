/*
 * affichage.c
 *
 *  Created on: 2 nov. 2026
 *      Author: jeanc
 */

#include "affichage.h"
#include "lcd_driver.h"

// Police Font16 fournie : 11 x 16 pixels, ecran 240 x 320 donc 21 col et 20 lignes
#define COLONNES 21u
#define LIGNES 20u
static uint16_t couleurTexte;
static uint16_t couleurFond;
static uint16_t colonne, ligne;
static uint8_t commande[8];
static uint8_t longueurCommande;

static void Affichage_ClearTexte(void)
{
    LCD_CopyColorToFrameBuffer(couleurFond);
    LCD_TransmitFrameBuffer();
    colonne = 0;
    ligne = 0;
}

static void Affichage_LigneSuivante(void)
{
    ligne++;
    if (ligne >= LIGNES) {
        //Choix de clearer l'�cran quand on arrive � la fin
        Affichage_ClearTexte();
    }
}

void Affichage_EcrireCaractere(uint8_t caractere)
{
    if (caractere == '\r') {
        colonne = 0;
        return;
    }
    if (caractere == '\n') {
        colonne = 0;
        Affichage_LigneSuivante();
        return;
    }
    if (caractere < 32 || caractere > 126) {
        return;
    }
    if (colonne >= COLONNES) {
        colonne = 0;
        Affichage_LigneSuivante();
    }
    LCD_WriteChar(caractere, couleurFond, couleurTexte, colonne * 11, ligne * 16); //11 et 16 sont la taille des caract�res
    colonne++;
}

void Affichage_TerminerReception(void)
{
	//Pour afficher les caract�res qui pourraient �tre commande aussi
    uint8_t i;
    for (i = 0; i < longueurCommande; i++) {
        Affichage_EcrireCaractere(commande[i]);
    }
    longueurCommande = 0;
}

void Affichage_TraiterOctet(uint8_t octet)
{
    uint16_t rouge, vert, bleu, couleur;

    if (longueurCommande == 1 && octet != 'C') {
    	//On affiche car ce n'est pas uine commande
        Affichage_TerminerReception();
    } else if (longueurCommande >= 2 && (octet < '0' || octet > '9')) {
    	//On affiche car ce n'est pas des chiffres donc invalide
        Affichage_TerminerReception();
    }

    if (longueurCommande == 0) {
        if (octet == 'S' || octet == 'B') {
        	//D�but d'une commande
            commande[longueurCommande++] = octet;
        } else {
            Affichage_EcrireCaractere(octet);
        }
        return;
    }

    //Si on a une commande en cours et pas d'erreur
    commande[longueurCommande++] = octet;
    if (longueurCommande != 8) {
        return;
    }

    //Si la commande est compl�te et valide
    rouge = (commande[2] - '0') * 10 + commande[3] - '0';
    vert  = (commande[4] - '0') * 10 + commande[5] - '0';
    bleu  = (commande[6] - '0') * 10 + commande[7] - '0';
    if (rouge > 31 || vert > 63 || bleu > 31) {
    	//Commande invalide, on affiche ce qu'on a recu
        Affichage_TerminerReception();
        return;
    }
    couleur = rouge * 2048u + vert * 32u + bleu;
    if (commande[0] == 'S') {
        couleurTexte = couleur;
    } else {
        couleurFond = couleur;
        Affichage_ClearTexte();
    }
    longueurCommande = 0;
}

void Affichage_Init(void)
{
    couleurTexte = 0xFFFF;
    couleurFond = 0x0000;
    longueurCommande = 0;
    Affichage_ClearTexte();
}
