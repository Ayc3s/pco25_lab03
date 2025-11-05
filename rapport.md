# PCO LAB03 - BADER SANTOS

`autheur` : Gabriel Bader, Mauro Santos

# Introduction

Ce rapport présente les choix de conception du labo3 effectués pour la gestion des sections critiques et l’utilisation des mutex.

---

# Choix d'implémentation


## Mutex

Nous avons décidé d'implémenter les mutex en tant qu'attributs de classe afin de compartimentaliser les ressources accessibles.
Nous avons commencé ajouter `moneyMutex` et `stockMutex` dans la classe seller à fin de protèger les resources critiques `money`et `stock` respectivement.
Dans le cas de `clinic`  nous avons aussi ajouté `unpaidBillsMutex` à fin de protèger le tableau de `unpaidbills` (dans `Insurance` nous avons utilisé le `stockMutex` pour éviter d'avoir un mutex déclaré dans le vide)

### Seller class

~~~ c++
class Seller {
protected:
// voici les mutex -------------------------
    PcoMutex moneyMutex;
    PcoMutex stockMutex;
public:
    /**
     * @brief Constructs a Seller with initial funds and unique identifier.
     * @param money Initial amount of money available.
     * @param uniqueId Unique identifier for this seller instance.
     */
    Seller(int money, int uniqueId) : money(money), uniqueId(uniqueId) {
        logger().setVerbosity(1);
    }
~~~

### Exemple insurance.cpp

~~~ c++

void Insurance::receiveContributions() {

    // utilisation du mutex pour bloquer money
    moneyMutex.lock();
    money += INSURANCE_CONTRIBUTION;
    moneyMutex.unlock();
}

void Insurance::invoice(int bill, Seller* who) 
    // utilisation du mutex pour bloquer stock
    stockMutex.lock();
    unpaidBills.emplace_back(who, bill);
    stockMutex.unlock();
}
~~~

En procédant ainsi, nous ne bloquons pas en simultané plusieurs catégories de variables.
La ou on aurait pu déclarer un mutex global, pour toute les catégories de variables, qui aurait bloqué tout les thread à chaque accès critique.

En reprenant l'exemple de insurance.cpp, on peut voir que notre implémentation permet que lorsque stock par exemple est bloqué, nous pouvons tout de même travailler sur money.


## Séction critique

Toujours dans l'optique d'optimiser et de ne pas verrouiller des ressources, nous avons fait attention de garder les sections critiques les plus courtes possible.
Pour trouver les sections critiques, nous avons analyser et trouver les sections de code ou plusieurs threads accedent en même temps aux mêmes ressources. Et dans un second temps protégé par le mutex adéquat.

### Exemple ambule.cpp

~~~ c++

void Ambulance::sendPatients() {
    if (hospitals.empty()) return;

    int nbPatientsToTransfer = 1 + rand() % 5;
    int available = 0;
    // verrous seulement lors de ressource partagée
    stockMutex.lock();
    available = stocks[ItemType::SickPatient];
    stockMutex.unlock();
    if (available <= 0) return;

    const int salary = getEmployeeSalary(EmployeeType::EmergencyStaff);
    // verrous seulement lors de ressource partagée
    moneyMutex.lock();
    if (money < salary) {
        moneyMutex.unlock();
        return;
    }
    money -= salary;
    nbEmployeesPaid += 1;
    moneyMutex.unlock();

    Seller* hospital = chooseRandomSeller(hospitals);
    int toSend = std::min(nbPatientsToTransfer, available);
    int accepted = hospital->transfer(ItemType::SickPatient, toSend);

    if (accepted > 0) {
    // verrous seulement lors de ressource partagée
        stockMutex.lock();
        stocks[ItemType::SickPatient] -= accepted;
        stockMutex.unlock();

        if (insurance) {
            insurance->invoice(accepted * getCostPerService(ServiceType::Transport), this);
        }
    } else {
    // verrous seulement lors de ressource partagée
        moneyMutex.lock();
        money += salary;
        nbEmployeesPaid -= 1;
        moneyMutex.unlock();
    }
}

~~~

> *A ajouter aussi que toute nos fonctions rendent leurs mutex avant d'en appeler une autre. Voir le code complet pour plus d'exemples*

## Test


| Nom du test                                                          | Objectif du test                                                                                               | Ce qu’il vérifie                                                            | Conclusion si le test passe                               |
| -------------------------------------------------------------------- | -------------------------------------------------------------------------------------------------------------- | --------------------------------------------------------------------------- | --------------------------------------------------------- |
| **SendPatients_Success**                                             | Vérifie qu’une ambulance avec des patients et des fonds peut les transférer à un hôpital et recevoir paiement. | Diminution des patients, augmentation du fonds, hôpital reçoit des malades. | Le flux ambulance → hôpital → assurance fonctionne.       |
| **SendPatients_Fails_When_NoPatients**                               | Cas sans patients.                                                                                             | Aucun transfert, aucun changement de fonds.                                 | La logique empêche les transferts vides.                  |
| **SendPatients_Fails_When_NotEnoughMoneyForSalary**                  | Vérifie qu’on ne travaille pas sans payer les employés.                                                        | Aucun transfert si fonds insuffisants.                                      | Les contraintes salariales sont respectées.               |
| **PaySuccess**                                                       | Vérifie la méthode `pay`.                                                                                      | Augmente correctement le fond.                                              | Le paiement entrant fonctionne.                           |
| **FundsDeltaMatchesSalaryAndTransportBill_OnSuccess**                | Test d’équilibre économique.                                                                                   | Δfonds = -salaire + transférés × prix.                                      | La comptabilité est exacte.                               |
| **AmbulanceThrows**                                                  | Vérifie les méthodes interdites.                                                                               | Exceptions sur `buy`, `transfer`, `invoice`.                                | L’interface respecte ses limites.                         |
| **PayIsThreadSafeAndIncreasesFunds**                                 | Test de concurrence.                                                                                           | Fonds finaux corrects malgré accès simultané.                               | La méthode `pay` est thread-safe.                         |
| **OrderResources_BuysMissing_OnNoStock**                             | Vérifie l’approvisionnement automatique.                                                                       | Achats réussis, stocks mis à jour.                                          | Le réapprovisionnement automatique fonctionne.            |
| **HasResourcesThenTreatOne_ConsumesResourcesAndMovesPatientToRehab** | Test du traitement complet d’un patient.                                                                       | Consomme ressources, déplace patient, paie le personnel.                    | Le cycle de soin fonctionne.                              |
| **TreatOne_Fails_WithoutMoney**                                      | Cas de manque de fonds.                                                                                        | Aucun soin ni paiement.                                                     | Respect du budget minimal.                                |
| **SendPatientsToRehab_InvoicesInsuranceAndReducesRehabStock**        | Vérifie le transfert vers l’hôpital de rééducation.                                                            | Patients transférés, assurance facturée, fonds augmentés.                   | La facturation automatique est correcte.                  |
| **Transfer_AcceptsSickPatientsOnly_AndOnlyIfNoDebtAndNoUnpaidBills** | Test des règles d’admission.                                                                                   | Seuls les malades sont acceptés et si la clinique est solvable.             | La validation des transferts est correcte.                |
| **PayBills_PaysWhenFundsSufficient**                                 | Test de paiement des fournisseurs.                                                                             | Factures payées si fonds suffisants.                                        | Gestion correcte des dettes.                              |
| **TransferNonSickReturnsZero_BuyAndInvoiceThrowIfCalled**            | Robustesse des méthodes interdites.                                                                            | Exceptions levées si usage abusif.                                          | Interface protégée.                                       |
| **ClinicPay_IsThreadSafeAndIncreasesFunds**                          | Vérifie la sécurité du multithreading.                                                                         | Fonds corrects après opérations concurrentes.                               | `pay()` est thread-safe.                                  |
| **Run_EndToEnd_TreatsAndTransfersAtLeastOnce**                       | Simulation complète (5 jours).                                                                                 | Flux complet : commandes, soins, transferts.                                | Le comportement global est stable et équilibré.           |
| **ReceivesSickPatientsRespectingFundsAndBeds**                       | Admission limitée par lits et fonds.                                                                           | Pas de dépassement de capacité.                                             | Les contraintes physiques et financières sont respectées. |
| **ReceivesRehabPatientsStartsTimers**                                | Vérifie le traitement de rééducation.                                                                          | Patients traités, argent reçu, libération progressive.                      | Le suivi des patients en rééducation est correct.         |
| **payNursingStaffDeductsMoneyAndCountsEmployees**                    | Paiement des soignants.                                                                                        | Diminution des fonds, compteur d’employés payé.                             | Gestion salariale conforme.                               |
| **TransferSickPatientsToClinicMovesSomeAndInvoicesInsurance**        | Vérifie la sortie de patients vers les cliniques.                                                              | Patients transférés, facturation assurance correcte.                        | Coordination hôpital → clinique valide.                   |
| **HospitalPay_IsThreadSafeAndIncreasesFunds**                        | Test concurrentiel.                                                                                            | Fonds finaux corrects.                                                      | Méthode `pay` thread-safe.                                |
| **EndToEndShortRunDoesMeaningfulWork**                               | Simulation complète sur plusieurs jours.                                                                       | Bilan équilibré (fonds initiaux = finaux).                                  | Le système global est économiquement stable.              |
| **InvoiceQueuesBills_AndPayBillsPaysWhenFundsSufficient**            | Vérifie la gestion des factures.                                                                               | Factures en attente payées dès que fonds suffisants.                        | La file d’attente et les paiements sont corrects.         |
| **ConcurrentInvoicesAccumulateThenGetPaid**                          | Test multithread de facturation.                                                                               | Factures concurrentes cumulées, paiement juste.                             | Synchronisation correcte.                                 |
| **RunPaysBillsInLoop**                                               | Vérifie la boucle d’exécution de l’assurance.                                                                  | Paiement des factures au fil des jours.                                     | L’assurance fonctionne en continu correctement.           |
| **SellsResource_MatchesCatalog**                                     | Vérifie le catalogue du fournisseur.                                                                           | Ne vend que les ressources listées.                                         | Catalogue cohérent.                                       |
| **Buy_ReturnsZero_WhenInsufficientStock**                            | Test d’achat impossible.                                                                                       | Retourne 0 si pas de stock.                                                 | Gestion correcte des ruptures.                            |
| **Buy_ReducesStock_AndReturnsCorrectBill**                           | Achat réussi.                                                                                                  | Décrémente le stock, calcule facture correcte.                              | Logique de vente valide.                                  |
| **Pay_IncreasesFunds**                                               | Test basique de paiement reçu.                                                                                 | Fonds augmentent.                                                           | Réception d’argent correcte.                              |
| **SupplierPay_IsThreadSafe**                                         | Test concurrentiel.                                                                                            | Fonds finaux corrects.                                                      | `pay()` thread-safe.                                      |
| **ProducesItemsWhenFundsSufficient**                                 | Simulation journalière du fournisseur.                                                                         | Production journalière et paiement du personnel.                            | La production automatique fonctionne.                     |

> *tableau généré avec l'ia pour accompagner notre conclusion de test*

Tous nos tests ont été validés avec succès.  
Comme le montre le tableau ci-dessus, de nombreuses situations, y compris les scénarios multi-threads et des cas potentiels d’erreurs, ont été  vérifiées.  
Nous avons envisagé d’ajouter d’autres tests, mais avons estimé que l’ensemble actuel couvrait suffisamment les comportements essentiels et garantissait la fiabilité de notre implémentation.


# Conclusion

Ce bref rapport à demontré notre utilisation des mutex et nos choix d'implémentation.
Personnellement, ce labo était très utile à notre formation et nous à permis de mieux comprendre les mutex et les sections critiques.
