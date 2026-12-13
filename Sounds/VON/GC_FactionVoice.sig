AudioSignalResClass {
 Inputs {
  IOPItemInputClass {
   id 1
   name "IsInPlayerVehicle"
   tl -320 0
   children {
    2
   }
   valueMax 2
  }
 }
 Ops {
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
 }
}
