#include "clinic.h"
#include "costs.h"
#include <pcosynchro/pcothread.h>
#include <iostream>
#include <random>


Clinic::Clinic(int id, int fund, std::vector<ItemType> resourcesNeeded)
: Seller(fund, id), resourcesNeeded(std::move(resourcesNeeded)) {
    for (auto it : this->resourcesNeeded) {
        stocks[it] = 0;
    }

    stocks[ItemType::SickPatient] = 0;
    stocks[ItemType::RehabPatient] = 0;
}

void Clinic::run() {
    logger() << "Clinic " <<  uniqueId << " starting with fund " << money << std::endl;

    while (true) {
        clock->worker_wait_day_start();
        if (PcoThread::thisThread()->stopRequested()) break;

        // commander les ressources au début du jour
        orderResources();

        // Essayer de traiter le prochain patient
        processNextPatient();

        // Transférer les patients déjà traités vers un hôpital pour leur réhabilitation
        sendPatientsToRehab();

        // Payer les factures en retard
        payBills();

        clock->worker_end_day();
    }

    logger() << "Clinic " <<  uniqueId << " stopping with fund " << money << std::endl;
}


int Clinic::transfer(ItemType what, int qty) {
    if (what != ItemType::SickPatient) return 0;

    // section critique pour money et stock
    // vérification des fonds disponible pour accepter de nouveaux patients ou non
    moneyMutex.lock();
    stockMutex.lock();
    if (money <= 0 || !unpaidBills.empty()) {
        stockMutex.unlock();
        moneyMutex.unlock();
        return 0;
    }
    stocks[ItemType::SickPatient] += qty;
    stockMutex.unlock();
    moneyMutex.unlock();
    return qty;
}

bool Clinic::hasResourcesForTreatment() const {

  // on vérifie si toute les ressources nécessaires sont la pour le traitement
    for (auto res : resourcesNeeded) {
        auto it = stocks.find(res);
        if (it == stocks.end() || it->second <= 0)
            return false;
    }
    return true;

}

void Clinic::payBills() {

  // on accède section critique pour les unpaidBill
    moneyMutex.lock();
    unpaidBillsMutex.lock();

    // on parcout toute les unpaidBills
    for (auto it = unpaidBills.begin(); it != unpaidBills.end();) {
        Supplier* s = it->first;
        int amount = it->second;
        // si clinique a assez d'argent on paye
        if (money >= amount) {
            money -= amount;
            s->pay(amount);
            it = unpaidBills.erase(it);
        } else {
            ++it; // sinon on garde pour plus tard
        }
    }
    moneyMutex.unlock();
    unpaidBillsMutex.unlock();
}

void Clinic::processNextPatient() {

  // vérifie si y'a un patient
    stockMutex.lock();
    if (stocks[ItemType::SickPatient] <= 0) {
        stockMutex.unlock();
        return;
    }
    stockMutex.unlock();

    // vérification pour si on a les ressources
    if (!hasResourcesForTreatment())
        return;

    // vérification de si on peut payer le spécialiste
    int salary = getEmployeeSalary(EmployeeType::TreatmentSpecialist);

    moneyMutex.lock();
    if (money < salary) {
        moneyMutex.unlock();
        return;
    }
    // on paye
    money -= salary;
    nbEmployeesPaid++;
    moneyMutex.unlock();

    stockMutex.lock();
    for (auto res : resourcesNeeded) {
        stocks[res] = std::max(0, stocks[res] - 1);
    }

    if (stocks[ItemType::SickPatient] > 0) {
        stocks[ItemType::SickPatient]--;
        stocks[ItemType::RehabPatient]++;
    }
    stockMutex.unlock();

}


void Clinic::sendPatientsToRehab() {
    stockMutex.lock();
    int rehabReady = stocks[ItemType::RehabPatient];
    bool hasHosp = !hospitals.empty();
    stockMutex.unlock();

    // si aucun patient + aucun hopital dispo return
    if (rehabReady <= 0 || !hasHosp) return;

    Seller* hospital = Seller::chooseRandomSeller(hospitals);

    // Tente de transférer un patient en rééducation.
    int transferred = hospital->transfer(ItemType::RehabPatient, 1);

    // si transfer
    if (transferred > 0) {
        stockMutex.lock();
        stocks[ItemType::RehabPatient]--;
        stockMutex.unlock();

        if (insurance) {
            int bill = getCostPerService(ServiceType::Treatment);
            insurance->invoice(bill, this);
        }
    }
}

void Clinic::orderResources() {

    unpaidBillsMutex.lock();
    if (!unpaidBills.empty()) {
        unpaidBillsMutex.unlock();
        return;
    }

    // liste des ressource a commander
    std::vector<ItemType> order;
    for (auto res : resourcesNeeded) {
        auto it = stocks.find(res);
        if (it == stocks.end() || it->second <= 0) {
            order.push_back(res);
        }
    }
    unpaidBillsMutex.unlock();

    // commande auprès fournisseur
    for (auto item : order) {
        Supplier* chosen = nullptr;

        for (auto* s : suppliers) {
            Supplier* supplier = dynamic_cast<Supplier*>(s);
            if (!supplier) continue;

            if (!supplier->sellsResource(item)) continue;

            // on tente d'acheter
            int cost = supplier->buy(item, 1);


            // si ok
            if (cost > 0) {
                chosen = supplier;

                const int unitCost = getCostPerUnit(item);

                int bill = (cost == unitCost) ? cost : (unitCost * cost);

                stockMutex.lock();
                unpaidBillsMutex.lock();
                unpaidBills.emplace_back(chosen, bill);
                stocks[item] += 1; // on a bien reçu 1 unité
                unpaidBillsMutex.unlock();
                stockMutex.unlock();

                break;
            }
        }
    }
}


void Clinic::treatOne() {

  // vérification ressources nécessaires
    if (!hasResourcesForTreatment())
        return;

    const int salary = getEmployeeSalary(EmployeeType::TreatmentSpecialist);

    moneyMutex.lock();
    if (money < salary) {
        moneyMutex.unlock();
        return;
    }

    money -= salary;
    nbEmployeesPaid++;
    moneyMutex.unlock();

    // utilisation du matériel pour le traitement
    for (auto res : resourcesNeeded) {
        stockMutex.lock();
        stocks[res]--;
        stockMutex.unlock();
    }

    stockMutex.lock();
    if (stocks[ItemType::SickPatient] > 0) {
        stocks[ItemType::SickPatient]--;
        stocks[ItemType::RehabPatient]++;
    }
    stockMutex.unlock();
}


void Clinic::pay(int bill) {
    moneyMutex.lock();
    money += bill;
    moneyMutex.unlock();
}

Supplier *Clinic::chooseRandomSupplier(ItemType item) {
    std::vector<Supplier*> availableSuppliers;

    // Sélectionner les Suppliers qui ont la ressource recherchée
    for (Seller* seller : suppliers) {
        auto* sup = dynamic_cast<Supplier*>(seller);
        if (sup->sellsResource(item)) {
            availableSuppliers.push_back(sup);
        }
    }

    // Choisir aléatoirement un Supplier dans la liste
    assert(availableSuppliers.size());
    std::vector<Supplier*> out;
    std::sample(availableSuppliers.begin(), availableSuppliers.end(), std::back_inserter(out),
            1, std::mt19937{std::random_device{}()});
    return out.front();
}

void Clinic::setHospitalsAndSuppliers(std::vector<Seller*> hospitals, std::vector<Seller*> suppliers) {
    this->hospitals = hospitals;
    this->suppliers = suppliers;
}

void Clinic::setInsurance(Seller* ins) { 
    insurance = ins; 
}


int Clinic::getTreatmentCost() {
    return 0;
}

int Clinic::getWaitingPatients() {
    return stocks[ItemType::SickPatient];
}

int Clinic::getNumberPatients() {
    return stocks[ItemType::SickPatient] + stocks[ItemType::RehabPatient];
}

Pulmonology::Pulmonology(int uniqueId, int fund) :
    Clinic::Clinic(uniqueId, fund, {ItemType::Pill, ItemType::Thermometer}) {}

Cardiology::Cardiology(int uniqueId, int fund) :
    Clinic::Clinic(uniqueId, fund, {ItemType::Syringe, ItemType::Stethoscope}) {}

Neurology::Neurology(int uniqueId, int fund) :
    Clinic::Clinic(uniqueId, fund, {ItemType::Pill, ItemType::Scalpel}) {}
