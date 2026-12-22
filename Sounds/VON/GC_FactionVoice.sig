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
   id 2
   name "Clean speech gain"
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
   Intervals {
    IOPItemOpConvertorRange Lowered {
     min 1.5
     max 2.5
     "out" 0.3
    }
    IOPItemOpConvertorRange Normal {
     min 2.5
     max 3.5
     "out" 1
    }
   }
  }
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
 }
 Outputs {
  IOPItemOutputClass {
   id 3
   name "Gain"
   tl 320 0
   input 2
  }
  IOPItemOutputClass {
   id 5
   name "Radio"
   tl 320 192
   input 4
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
 compiled IOPCompiledClass {
  visited {
   5 7 135 6 134
  }
  ins {
   IOPCompiledIn {
    data {
     2 3 65539
    }
   }
  }
  ops {
   IOPCompiledOp {
    data {
     1 2 2 0 0
    }
   }
   IOPCompiledOp {
    data {
     1 65538 2 0 0
    }
   }
  }
  outs {
   IOPCompiledOut {
    data {
     0
    }
   }
   IOPCompiledOut {
    data {
     0
    }
   }
  }
  processed 5
  version 2
 }
}
