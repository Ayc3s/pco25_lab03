// ambulance.cpp
#include "ambulance.h"
#include "costs.h"
#include <pcosynchro/pcothread.h>


Ambulance::Ambulance(int id, int fund,
                     std::vector<ItemType> resourcesSupplied,
                     std::map<ItemType,int> initialStocks)
: Seller(fund, id), resourcesSupplied(resourcesSupplied) {
    for (auto it : resourcesSupplied) {
        stocks[it] = initialStocks.count(it) ? initialStocks[it] : 0;
    }
}

void Ambulance::run() {
    logger() << "Ambulance " <<  uniqueId << " starting with fund " << money << std::endl;

    while (true) {
        clock->worker_wait_day_start();
        if (PcoThread::thisThread()->stopRequested()) break;

        sendPatients();

        clock->worker_end_day();
    }

    logger() << "Ambulance " <<  uniqueId << " stopping with fund " << money << std::endl;
}

void Ambulance::sendPatients() {
    if (hospitals.empty()) return;

    // on détermine aléatoirement combien de patients on souhaite transférer
    int nbPatientsToTransfer = 1 + rand() % 5;
    int available = 0;


    stockMutex.lock();
    available = stocks[ItemType::SickPatient];
    stockMutex.unlock();
    if (available <= 0) return;

    const int salary = getEmployeeSalary(EmployeeType::EmergencyStaff);
    moneyMutex.lock();

    // Si les fonds actuels ne permettent pas de payer
    if (money < salary) {
        moneyMutex.unlock();
        return;
    }

    // on paye et on incrémente le nombre d'employé payé
    money -= salary;
    nbEmployeesPaid += 1;
    moneyMutex.unlock();

    Seller* hospital = chooseRandomSeller(hospitals);
    int toSend = std::min(nbPatientsToTransfer, available);
    int accepted = hospital->transfer(ItemType::SickPatient, toSend);

    if (accepted > 0) {
        stockMutex.lock();
        stocks[ItemType::SickPatient] -= accepted;
        stockMutex.unlock();

        if (insurance) {
            insurance->invoice(accepted * getCostPerService(ServiceType::Transport), this);
        }
    } else {
        // Si aucun hôpital n’a accepté le transfert,
        // on annule le paiement du salaire
        moneyMutex.lock();
        money += salary;
        nbEmployeesPaid -= 1;
        moneyMutex.unlock();
    }
}


void Ambulance::pay(int bill) {
    moneyMutex.lock();
    money += bill;
    moneyMutex.unlock();
}

void Ambulance::setHospitals(std::vector<Seller*> h) {
    hospitals = std::move(h);
}

void Ambulance::setInsurance(Seller* ins) { 
    insurance = ins; 
}

int Ambulance::getNumberPatients() {
    return stocks[ItemType::SickPatient];
}
