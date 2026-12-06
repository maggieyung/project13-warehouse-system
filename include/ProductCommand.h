#ifndef PRODUCTCOMMAND_H
#define PRODUCTCOMMAND_H

#include "ProductCatalog.h"
#include <iostream>
#include <string>

void runProductCommand(
    ProductCatalog& catalog,
    const std::string& command,
    std::istream& input,
    std::ostream& output);

#endif