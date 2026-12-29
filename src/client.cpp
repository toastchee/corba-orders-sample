// Places one order, then waits for the order server to call back.
// Usage: client [ORB options] <item> <quantity>
#include "OrdersS.h"
#include "common.h"

#include <chrono>

class CallbackImpl : public POA_Lab::OrderCallback
{
public:
  void status_changed(CORBA::Long order_id, const char* status) override
  {
    std::cout << "[client] callback: order " << order_id << " is " << status << std::endl;
    received = true;
  }

  bool received = false;
};

int main(int argc, char* argv[])
{
  try
  {
    CORBA::ORB_var orb = CORBA::ORB_init(argc, argv);  // removes the -ORB options
    if (argc != 3)
    {
      std::cerr << "usage: client <item> <quantity>" << std::endl;
      return 2;
    }
    const char* item = argv[1];
    const CORBA::Long quantity = std::stoi(argv[2]);

    lab::install_signal_handlers();
    PortableServer::POA_var poa = lab::activate_root_poa(orb.in());

    // The client is a small server too: it hosts the callback object.
    PortableServer::Servant_var<CallbackImpl> servant = new CallbackImpl;
    PortableServer::ObjectId_var id = poa->activate_object(servant.in());
    CORBA::Object_var ref = poa->id_to_reference(id.in());
    Lab::OrderCallback_var callback = Lab::OrderCallback::_narrow(ref.in());

    Lab::OrderService_var orders = lab::find<Lab::OrderService>(orb.in(), "OrderService");
    const CORBA::Long order_id = orders->place_order(item, quantity, callback.in());
    std::cout << "[client] order " << order_id << " accepted, waiting for callback" << std::endl;

    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(10);
    while (!servant->received && !lab::stop_requested
           && std::chrono::steady_clock::now() < deadline)
      lab::serve_briefly(orb.in());

    const bool received = servant->received;
    if (!received)
      std::cerr << "[client] no callback arrived" << std::endl;
    poa->destroy(true, true);
    orb->destroy();
    return received ? 0 : 1;
  }
  catch (const Lab::OutOfStock& e)
  {
    std::cerr << "[client] refused: only " << e.available << " x " << e.item.in()
              << " left" << std::endl;
  }
  catch (const Lab::UnknownItem& e)
  {
    std::cerr << "[client] refused: no such item '" << e.item.in() << "'" << std::endl;
  }
  catch (const Lab::BadQuantity& e)
  {
    std::cerr << "[client] refused: bad quantity " << e.quantity << std::endl;
  }
  catch (const CosNaming::NamingContext::NotFound&)
  {
    std::cerr << "[client] OrderService is not registered. Start the servers first." << std::endl;
  }
  catch (const CORBA::Exception& e)
  {
    std::cerr << "[client] CORBA error: " << e._info().c_str() << std::endl;
  }
  catch (const std::exception& e)
  {
    std::cerr << "[client] error: " << e.what() << std::endl;
  }
  return 1;
}
