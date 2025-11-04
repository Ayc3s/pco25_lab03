// hospital.cpp
#include "hospital.h"
#include "costs.h"
#include <pcosynchro/pcothread.h>


Hospital::Hospital(int id, int fund, int maxBeds)
: Seller(fund, id), maxBeds(maxBeds), nbNursingStaff(maxBeds) {
    stocks[ItemType::SickPatient] = 0;
    stocks[ItemType::RehabPatient] = 0;
}

void Hospital::run() {
    logger() << "Hospital " <<  uniqueId << " starting with fund " << money << ", maxBeds " << maxBeds << std::endl;

    while (true) {
        clock->worker_wait_day_start();
        if (PcoThread::thisThread()->stopRequested()) break;

        transferSickPatientsToClinic();
        updateRehab();
        payNursingStaff();

        clock->worker_end_day();
    }

    logger() << "Hospital " <<  uniqueId << " stopping with fund " << money << std::endl;
}

void Hospital::transferSickPatientsToClinic() {
    if (clinics.empty() || insurance == nullptr) return;

    int sendable = 0;
    stockMutex.lock();
    sendable = stocks[ItemType::SickPatient];
    if (sendable <= 0) { stockMutex.unlock(); return; }

    // On prépare le transfert et on terie les patient du stocks
    stocks[ItemType::SickPatient] = 0;
    stockMutex.unlock();

    // On choisit une clinique au hasard
    Seller* c = chooseRandomSeller(clinics);

    // on tente de les transférer
    int accepted = c->transfer(ItemType::SickPatient, sendable);

    // si pas accepter, on les remets dans le stock
    if (accepted < sendable) {
        stockMutex.lock();
        stocks[ItemType::SickPatient] += (sendable - accepted);
        stockMutex.unlock();
    }

    // si accepter, on gère la bill
    if (accepted > 0 && insurance != nullptr) {
        int bill = accepted * getCostPerService(ServiceType::PreTreatmentStay);
        insurance->invoice(bill, this);
    }
}

void Hospital::updateRehab() {
    int leaving = 0;
    stockMutex.lock();
    leaving = stocks[ItemType::RehabPatient];
    if (leaving <= 0) { stockMutex.unlock(); return; }

    // tout les patients en réeducation quitent l'hopital
    stocks[ItemType::RehabPatient] = 0;
    nbFreed += leaving;
    stockMutex.unlock();

    // on envoie facture
    if (insurance != nullptr) {
        insurance->invoice(leaving * getCostPerService(ServiceType::Rehab), this);
    }
}

void Hospital::payNursingStaff() {
    const int salary = getEmployeeSalary(EmployeeType::NursingStaff);
    moneyMutex.lock();
    money -= (nbNursingStaff * salary);
    nbEmployeesPaid += nbNursingStaff;
    moneyMutex.unlock();
}

void Hospital::pay(int bill) {
    moneyMutex.lock();
    money += bill;
    moneyMutex.unlock();
}

int Hospital::transfer(ItemType what, int qty) {
    if (qty <= 0) return 0;

    int accepted = 0;
    moneyMutex.lock();
    stockMutex.lock();

    // cas 1 transfert de patients malades vers l’hopital.
    if (what == ItemType::SickPatient) {
        if (money <= 0) {
            stockMutex.unlock();
            moneyMutex.unlock();
            return 0;
        }

        // calcul du nombre de lit dispo pour savoir si on peut les accepter
        int occupied = stocks[ItemType::SickPatient] + stocks[ItemType::RehabPatient];
        int capacity = std::max(0, maxBeds - occupied);
        accepted = std::min(qty, capacity);
        stocks[ItemType::SickPatient] += accepted;
        stockMutex.unlock();
        moneyMutex.unlock();
        return accepted;

      // cas 2 transfert de patients en rééducation.
    } if (what == ItemType::RehabPatient) {
        stocks[ItemType::RehabPatient] += qty;
        stockMutex.unlock();
        moneyMutex.unlock();
        return qty;
    }
    stockMutex.unlock();
    moneyMutex.unlock();
    return 0;
}

int Hospital::getNumberPatients() {
    return stocks[ItemType::SickPatient] + stocks[ItemType::RehabPatient] + nbFreed;
}

void Hospital::setClinics(std::vector<Seller*> c) {
    clinics = std::move(c);
}

void Hospital::setInsurance(Seller* ins) { 
    insurance = ins; 
}
