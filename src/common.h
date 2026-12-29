// Helpers shared by the servers and the client.
#pragma once

#include "orbsvcs/CosNamingC.h"
#include "tao/PortableServer/PortableServer.h"
#include "ace/Time_Value.h"

#include <csignal>
#include <iostream>
#include <stdexcept>
#include <string>

namespace lab
{
  inline volatile std::sig_atomic_t stop_requested = 0;

  inline void install_signal_handlers()
  {
    auto handler = [](int) { stop_requested = 1; };
    std::signal(SIGINT, handler);
    std::signal(SIGTERM, handler);
  }

  // Handle incoming calls for a moment, then return so we can check for Ctrl+C.
  inline void serve_briefly(CORBA::ORB_ptr orb)
  {
    ACE_Time_Value slice(0, 200 * 1000);
    orb->perform_work(slice);
  }

  // The root POA is the object that routes incoming calls to our C++ objects.
  // References made from it are TRANSIENT: they stop working when this process
  // exits. The client's callback uses it; the servers use activate_persistent.
  inline PortableServer::POA_ptr activate_root_poa(CORBA::ORB_ptr orb)
  {
    CORBA::Object_var obj = orb->resolve_initial_references("RootPOA");
    PortableServer::POA_var poa = PortableServer::POA::_narrow(obj.in());
    PortableServer::POAManager_var manager = poa->the_POAManager();
    manager->activate();
    return poa._retn();
  }

  // Activates a servant so that references to it survive a restart. That needs:
  //   1. PERSISTENT: the reference is not tied to this one process
  //   2. USER_ID:    we pick the object's ID, so it is the same every time
  //   3. a fixed port, set with -ORBListenEndpoints on the command line
  inline CORBA::Object_ptr activate_persistent(PortableServer::POA_ptr root,
                                               const char* id,
                                               PortableServer::Servant servant)
  {
    CORBA::PolicyList policies(2);
    policies.length(2);
    policies[0] = root->create_lifespan_policy(PortableServer::PERSISTENT);
    policies[1] = root->create_id_assignment_policy(PortableServer::USER_ID);

    // The POA's name is part of the reference too, so it must not change.
    PortableServer::POAManager_var manager = root->the_POAManager();
    PortableServer::POA_var poa = root->create_POA("Persistent", manager.in(), policies);
    for (CORBA::ULong i = 0; i < policies.length(); ++i)
      policies[i]->destroy();

    PortableServer::ObjectId_var oid = PortableServer::string_to_ObjectId(id);
    poa->activate_object_with_id(oid.in(), servant);
    return poa->id_to_reference(oid.in());
  }

  // Where this looks is decided by -ORBInitRef on the command line.
  inline CosNaming::NamingContext_ptr naming_service(CORBA::ORB_ptr orb)
  {
    CORBA::Object_var obj = orb->resolve_initial_references("NameService");
    CosNaming::NamingContext_var naming = CosNaming::NamingContext::_narrow(obj.in());
    if (CORBA::is_nil(naming.in()))
      throw std::runtime_error("the Naming Service reference is nil");
    return naming._retn();
  }

  inline CosNaming::Name make_name(const char* id)
  {
    CosNaming::Name name(1);
    name.length(1);
    name[0].id = CORBA::string_dup(id);
    return name;
  }

  inline void publish(CORBA::ORB_ptr orb, const char* id, CORBA::Object_ptr object)
  {
    CosNaming::NamingContext_var naming = naming_service(orb);
    naming->rebind(make_name(id), object);  // rebind replaces any old entry
  }

  template <class Interface>
  typename Interface::_ptr_type find(CORBA::ORB_ptr orb, const char* id)
  {
    CosNaming::NamingContext_var naming = naming_service(orb);
    CORBA::Object_var obj = naming->resolve(make_name(id));
    typename Interface::_var_type result = Interface::_narrow(obj.in());
    if (CORBA::is_nil(result.in()))
      throw std::runtime_error(std::string(id) + " has the wrong type");
    return result._retn();
  }
}
