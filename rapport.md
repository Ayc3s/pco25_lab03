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

Pour la partie test, nous avons éstimé que les tests déjà implémenté sont suffisant pour tester notre implémentation.
Donc nous n'en n'avons pas ajouté.


# Conclusion

Ce bref rapport à demontré notre utilisation des mutex et nos choix d'implémentation.
Personnellement, ce labo était très utile à notre formation et nous à permis de mieux comprendre les mutex et les sections critiques.
