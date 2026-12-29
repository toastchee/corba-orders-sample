// Takes orders, reserves stock from Inventory, then calls the client back.
#include "OrdersS.h"
#include "common.h"

#include <chrono>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <thread>

// Pretends to ship orders on its own thread, so place_order returns right away
// and the callback arrives later.
class Shipper
{
public:
  Shipper() : thread_([this] { run(); }) {}

  ~Shipper()
  {
    {
      std::lock_guard<std::mutex> lock(mutex_);
      stopping_ = true;
    }
    wake_.notify_all();
    thread_.join();
  }

  void ship(CORBA::Long order_id, Lab::OrderCallback_ptr callback)
  {
    {
      std::lock_guard<std::mutex> lock(mutex_);
      jobs_.push_back({order_id, Lab::OrderCallback::_duplicate(callback)});
    }
    wake_.notify_all();
  }

private:
  struct Job
  {
    CORBA::Long order_id;
    Lab::OrderCallback_var callback;
  };

  void run()
  {
    std::unique_lock<std::mutex> lock(mutex_);
    while (true)
    {
      wake_.wait(lock, [this] { return stopping_ || !jobs_.empty(); });
      if (stopping_)
        return;
      Job job = jobs_.front();
      jobs_.pop_front();

      // "Shipping" takes a second, unless we are asked to stop.
      if (wake_.wait_for(lock, std::chrono::seconds(1), [this] { return stopping_; }))
        return;

      lock.unlock();
      notify(job);
      lock.lock();
    }
  }

  static void notify(const Job& job)
  {
    try
    {
      // This is a new connection from the server back to the client.
      job.callback->status_changed(job.order_id, "SHIPPED");
      std::cout << "[orders] told client order " << job.order_id
                << " has shipped" << std::endl;
    }
    catch (const CORBA::Exception& e)
    {
      std::cerr << "[orders] could not reach client for order " << job.order_id
                << ": " << e._name() << std::endl;
    }
  }

  std::mutex mutex_;
  std::condition_variable wake_;
  std::deque<Job> jobs_;
  bool stopping_ = false;
  std::thread thread_;  // last, so everything above exists before it starts
};

class OrderServiceImpl : public POA_Lab::OrderService
{
public:
  OrderServiceImpl(Lab::Inventory_ptr inventory, Shipper& shipper)
    : inventory_(Lab::Inventory::_duplicate(inventory)), shipper_(shipper) {}

  CORBA::Long place_order(const char* item, CORBA::Long quantity,
                          Lab::OrderCallback_ptr callback) override
  {
    // If Inventory refuses, its exception passes straight through to the client.
    inventory_->reserve(item, quantity);

    const CORBA::Long order_id = ++last_order_id_;
    std::cout << "[orders] order " << order_id << ": " << quantity << " x "
              << item << std::endl;
    if (!CORBA::is_nil(callback))
      shipper_.ship(order_id, callback);
    return order_id;
  }

private:
  // Looked up once at startup and kept. It stays valid when Inventory restarts
  // because Inventory's port and object ID are always the same.
  Lab::Inventory_var inventory_;
  Shipper& shipper_;
  CORBA::Long last_order_id_ = 0;
};

int main(int argc, char* argv[])
{
  try
  {
    CORBA::ORB_var orb = CORBA::ORB_init(argc, argv);
    lab::install_signal_handlers();
    PortableServer::POA_var poa = lab::activate_root_poa(orb.in());

    Lab::Inventory_var inventory = lab::find<Lab::Inventory>(orb.in(), "Inventory");
    {
      Shipper shipper;
      PortableServer::Servant_var<OrderServiceImpl> servant =
        new OrderServiceImpl(inventory.in(), shipper);
      CORBA::Object_var ref = lab::activate_persistent(poa.in(), "OrderService", servant.in());
      lab::publish(orb.in(), "OrderService", ref.in());

      std::cout << "[orders] ready" << std::endl;
      while (!lab::stop_requested)
        lab::serve_briefly(orb.in());

      std::cout << "[orders] stopping" << std::endl;
      poa->destroy(true, true);
    }
    orb->destroy();
    return 0;
  }
  catch (const CosNaming::NamingContext::NotFound&)
  {
    std::cerr << "[orders] Inventory is not registered. Start it first." << std::endl;
  }
  catch (const CORBA::Exception& e)
  {
    std::cerr << "[orders] CORBA error: " << e._info().c_str() << std::endl;
  }
  catch (const std::exception& e)
  {
    std::cerr << "[orders] error: " << e.what() << std::endl;
  }
  return 1;
}
