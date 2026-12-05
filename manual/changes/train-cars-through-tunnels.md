---
title: Keep train cars with the locomotive through tunnels
category: fix
release: 26.12.0
targets: []
---

Under the Definitive rules a train's cars follow the locomotive's route cell by cell. A route
through a tunnel ended at the tunnel mouth for the cars, so the locomotive went through alone and
the cars waited at the entrance until its next order; on Tunnel Train-ing the train ran in two
pieces. The cars now follow the route through the tunnel and come out behind the locomotive.
