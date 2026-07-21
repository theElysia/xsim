module bitselect_lhs;
    reg [7:0] y;
    reg [3:0] a;
    initial begin
        y = 8'h00;
        a = 4'b1010;
        y[0] = 1;          // single bit: y becomes 0x01
        y[7:4] = a;        // range select: y becomes 0xA1
        $finish;
    end
endmodule
