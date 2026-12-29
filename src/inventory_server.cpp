// Holds stock levels in memory, so restarting it resets the stock.
#include "OrdersS.h"
#include "common.h"

#include <map>

class InventoryImpl : public POA_Lab::Inventory
{
public:
  CORBA::Long available(const char* item) override
  {
    return find(item)->second;
  }

  CORBA::Long reserve(const char* item, CORBA::Long quantity) override
  {
    auto entry = find(item);
    if (quantity <= 0)
      throw Lab::BadQuantity(quantity);
    if (entry->second < quantity)
      throw Lab::OutOfStock(item, entry->second);

    entry->second -= quantity;
    std::cout << "[inventory] reserved " << quantity << " x " << item
              << ", " << entry->second << " left" << std::endl;
    return entry->second;
  }

private:
  using Stock = std::map<std::string, CORBA::Long>;

  Stock::iterator find(const char* item)
  {
    auto entry = stock_.find(item);
    if (entry == stock_.end())
      throw Lab::UnknownItem(item);
    return entry;
  }

  // No lock needed: only the main thread handles calls.
  Stock stock_{{"widget", 10}, {"gadget", 3}};
};

int main(int argc, char* argv[])
{
  try
  {
    CORBA::ORB_var orb = CORBA::ORB_init(argc, argv);
    lab::install_signal_handlers();
    PortableServer::POA_var poa = lab::activate_root_poa(orb.in());

    PortableServer::Servant_var<InventoryImpl> servant = new InventoryImpl;
    CORBA::Object_var ref = lab::activate_persistent(poa.in(), "Inventory", servant.in());
    lab::publish(orb.in(), "Inventory", ref.in());

    std::cout << "[inventory] ready" << std::endl;
    while (!lab::stop_requested)
      lab::serve_briefly(orb.in());

    std::cout << "[inventory] stopping" << std::endl;
    poa->destroy(true, true);
    orb->destroy();
    return 0;
  }
  catch (const CORBA::Exception& e)
  {
    std::cerr << "[inventory] CORBA error: " << e._info().c_str() << std::endl;
  }
  catch (const std::exception& e)
  {
    std::cerr << "[inventory] error: " << e.what() << std::endl;
  }
  return 1;
}
