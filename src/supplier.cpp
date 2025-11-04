#include "supplier.h"
#include "costs.h"
#include <pcosynchro/pcothread.h>
#include <iostream>


Supplier::Supplier(int uniqueId, int fund, std::vector<ItemType> resourcesSupplied)
    : Seller(fund, uniqueId), resourcesSupplied(resourcesSupplied) {
    for (const auto& item : resourcesSupplied) {    
        stocks[item] = 0;    
    }
}

void Supplier::run() {
    logger() << "Supplier " <<  uniqueId << " starting with fund " << money << std::endl;

    while (true) {
        clock->worker_wait_day_start();
        if (PcoThread::thisThread()->stopRequested()) break;

        attemptToProduceResource();

        clock->worker_end_day();
    }

    logger() << "Supplier " <<  uniqueId << " stopping with fund " << money << std::endl;
}

void Supplier::attemptToProduceResource() {

    if (resourcesSupplied.empty()) return;

    const int salary = getEmployeeSalary(EmployeeType::Supplier);

    moneyMutex.lock();
    stockMutex.lock();

    //si on peut pas payer, on return
    if (money < salary) return;

    money -= salary;
    nbEmployeesPaid +=1;

    // on produit aleatoirement un item et on update le stock
    ItemType item = getRandomItemFromStock();
    stocks[item] +=1;

    stockMutex.unlock();
    moneyMutex.unlock();
}

int Supplier::buy(ItemType it, int qty) {

    if (!sellsResource(it) || qty <=0) return 0;

    stockMutex.lock();

    int sold = 0;

    // combien on peut en vendre
    int& st = stocks[it];
    sold = std::min(qty,st);

    // on retire la quantité vendue
    st -= sold;
    stockMutex.unlock();

    // retourne le prix total de la vente
    return sold * getCostPerUnit(it);
}

void Supplier::pay(int bill) {

    moneyMutex.lock();
    money += bill;
    moneyMutex.unlock();
}

int Supplier::getMaterialCost() {
    int totalCost = 0;
    for (const auto& item : resourcesSupplied) {
        totalCost += getCostPerUnit(item);
    }
    return totalCost;
}

bool Supplier::sellsResource(ItemType item) const {
    return std::find(resourcesSupplied.begin(), resourcesSupplied.end(), item) != resourcesSupplied.end();
}
