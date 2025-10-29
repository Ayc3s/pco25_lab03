#include "clinic.h"
#include "costs.h"
#include <pcosynchro/pcothread.h>
#include <iostream>
#include <random>

static PcoMutex mutex;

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

    mutex.lock();
    if (money <= 0 || !unpaidBills.empty()) {
        mutex.unlock();
        return 0;
    }
    stocks[ItemType::SickPatient] += qty;
    mutex.unlock();
    return qty;
}

bool Clinic::hasResourcesForTreatment() const {

    for (auto res : resourcesNeeded) {
        auto it = stocks.find(res);
        if (it == stocks.end() || it->second <= 0)
            return false;
    }
    return true;

}

void Clinic::payBills() {
    mutex.lock();
    for (auto it = unpaidBills.begin(); it != unpaidBills.end();) {
        Supplier* s = it->first;
        int amount = it->second;
        if (money >= amount) {
            money -= amount;
            mutex.unlock();
            s->pay(amount);
            mutex.lock();
            it = unpaidBills.erase(it);
        } else {
            ++it;
        }
    }
    mutex.unlock();
}

void Clinic::processNextPatient() {
    if (stocks[ItemType::SickPatient] <= 0) return;

    if (!hasResourcesForTreatment())
        return;

    int salary = getEmployeeSalary(EmployeeType::TreatmentSpecialist);

    if (money < salary) return;

    mutex.lock();
    money -= salary;
    nbEmployeesPaid++;
    mutex.unlock();

    for (auto res : resourcesNeeded) {
        mutex.lock();
        stocks[res]--;
        mutex.unlock();
    }
    treatOne();
}

void Clinic::sendPatientsToRehab() {
    mutex.lock();
    int rehabReady = stocks[ItemType::RehabPatient];
    bool hasHosp = !hospitals.empty();
    mutex.unlock();

    if (rehabReady <= 0 || !hasHosp) return;

    Seller* hospital = Seller::chooseRandomSeller(hospitals);

    int transferred = hospital->transfer(ItemType::RehabPatient, 1);

    if (transferred > 0) {
        mutex.lock();
        stocks[ItemType::RehabPatient]--;
        mutex.unlock();

        if (insurance) {
            int bill = getCostPerService(ServiceType::Treatment);
            insurance->invoice(bill, this);
        }
    }
}

void Clinic::orderResources() {

    mutex.lock();
    if (!unpaidBills.empty()) {
        mutex.unlock();
        return;
    }

    std::vector<ItemType> order;
    for (auto res : resourcesNeeded) {
        auto it = stocks.find(res);
        if (it == stocks.end() || it->second <= 0) {
            order.push_back(res);
        }
    }
    mutex.unlock();

    for (auto item : order) {
        Supplier* chosen = nullptr;

        for (auto* s : suppliers) {
            Supplier* supplier = dynamic_cast<Supplier*>(s);
            if (!supplier) continue;

            if (!supplier->sellsResource(item)) continue;

            int cost = supplier->buy(item, 1);

            if (cost > 0) {
                chosen = supplier;

                const int unitCost = getCostPerUnit(item);

                int bill = (cost == unitCost) ? cost : (unitCost * cost);


                mutex.lock();
                unpaidBills.emplace_back(chosen, bill);
                stocks[item] += 1; // on a bien reçu 1 unité
                mutex.unlock();

                break;
            }
        }
    }
}


void Clinic::treatOne() {
    if (!hasResourcesForTreatment())
        return;

    const int salary = getEmployeeSalary(EmployeeType::TreatmentSpecialist);

    mutex.lock();
    if (money < salary) {
        mutex.unlock();
        return;
    }

    money -= salary;
    nbEmployeesPaid++;
    mutex.unlock();

    for (auto res : resourcesNeeded) {
        mutex.lock();
        stocks[res]--;
        mutex.unlock();
    }

    mutex.lock();
    if (stocks[ItemType::SickPatient] > 0) {
        stocks[ItemType::SickPatient]--;
        stocks[ItemType::RehabPatient]++;
    }
    mutex.unlock();
}


void Clinic::pay(int bill) {
    mutex.lock();
    money += bill;
    mutex.unlock();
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
