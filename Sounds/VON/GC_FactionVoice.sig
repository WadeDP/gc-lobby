AudioSignalResClass {
 Inputs {
  IOPItemInputClass {
   id 1
   name "IsInPlayerVehicle"
   tl -320 0
   children {
    2 4
   }
   valueMax 3
  }
 }
 Ops {
  IOPItemOpConvertorClass {
   id 4
   name "Radio processing"
   tl 0 192
   children {
    5
   }
   inputs {
    ConnectionClass "1:0" {
     id 1
     port 0
    }
   }
   Default 1
   Intervals {
    IOPItemOpConvertorRange Spectator {
     min 1.5
     max 3.5
     "out" 0
    }
   }
  }
  IOPItemOpConvertorClass {
   id 2
   name "Faction voice gain"
   tl 0 0
   children {
    3
   }
   inputs {
    ConnectionClass "1:0" {
     id 1
     port 0
    }
   }
   Default 1
   Intervals {
    IOPItemOpConvertorRange Lowered {
     min 1.5
     max 2.5
     "out" 0.3
    }
   }
  }
 }
 Outputs {
  IOPItemOutputClass {
   id 5
   name "Radio"
   tl 320 192
   input 4
  }
  IOPItemOutputClass {
   id 3
   name "Gain"
   tl 320 0
   input 2
  }
 }
 Input_Order {
  ItemDetailListItemClass IsInPlayerVehicle {
   Name "IsInPlayerVehicle"
   Id 1
  }
 }
 Output_Order {
  ItemDetailListItemClass Gain {
   Name "Gain"
   Id 3
  }
  ItemDetailListItemClass Radio {
   Name "Radio"
   Id 5
  }
 }
}
