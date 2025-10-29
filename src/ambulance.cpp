// ambulance.cpp
#include "ambulance.h"
#include "costs.h"
#include <pcosynchro/pcothread.h>

static PcoMutex mutex;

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

    int nbPatientsToTransfer = 1 + rand() % 5;
    int available = 0;
    mutex.lock();
    available = stocks[ItemType::SickPatient];
    mutex.unlock();
    if (available <= 0) return;

    const int salary = getEmployeeSalary(EmployeeType::EmergencyStaff);
    mutex.lock();
    if (money < salary) {
        mutex.unlock();
        return;
    }
    money -= salary;
    nbEmployeesPaid += 1;
    mutex.unlock();

    Seller* hospital = chooseRandomSeller(hospitals);
    int toSend = std::min(nbPatientsToTransfer, available);
    int accepted = hospital->transfer(ItemType::SickPatient, toSend);

    if (accepted > 0) {
        mutex.lock();
        stocks[ItemType::SickPatient] -= accepted;
        mutex.unlock();

        if (insurance) {
            insurance->invoice(accepted * getCostPerService(ServiceType::Transport), this);
        }
    } else {
        mutex.lock();
        money += salary;
        nbEmployeesPaid -= 1;
        mutex.unlock();
    }
}


void Ambulance::pay(int bill) {
    mutex.lock();
    money += bill;
    mutex.unlock();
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
