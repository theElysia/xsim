/// Memory 自动检测测试: reg [7:0] mem [0:3]
/// 测试 unpacked array → Memory 自动创建 + 读写
module memory_test;
    reg [7:0] mem [0:3];     // 4-word, 8-bit memory
    reg [1:0] addr;
    wire [7:0] rdata;         // mem[addr]

    assign rdata = mem[addr]; // Memory read

    initial begin
        // Write to memory
        mem[0] = 8'hA5;
        mem[1] = 8'h3C;
        mem[2] = 8'hFF;
        mem[3] = 8'h00;

        addr = 2'd0;
        #1;
        $display("addr=%d rdata=%h", addr, rdata);

        addr = 2'd1;
        #1;
        $display("addr=%d rdata=%h", addr, rdata);

        addr = 2'd2;
        #1;
        $display("addr=%d rdata=%h", addr, rdata);

        addr = 2'd3;
        #1;
        $display("addr=%d rdata=%h", addr, rdata);

        $finish;
    end
endmodule
