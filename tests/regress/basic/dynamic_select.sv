/// 动态索引测试: a[i] / a[i+:4] 非常量索引
module dynamic_select;
    reg [7:0] a;
    reg [2:0] i;
    wire b;              // a[i] → 1-bit
    wire [3:0] c;        // a[i+:4] → 4-bit

    assign b = a[i];       // 动态 ElementSelect
    assign c = a[i+:4];    // 动态 RangeSelect (+:)

    initial begin
        a = 8'b10101100;   // bit pattern: 1 0 1 0 1 1 0 0
        i = 3'd2;          // a[2] = 1
        #1;
        $display("a=%b i=%d b=%b c=%b", a, i, b, c);

        i = 3'd5;          // a[5] = 0
        #1;
        $display("a=%b i=%d b=%b c=%b", a, i, b, c);

        i = 3'd3;          // a[6:3] = 1010? Wait a=10101100, a[6:3]=0101? No:
                           // a = bit7...bit0 = 1 0 1 0 1 1 0 0
                           // a[3+:4] = a[6:3] = bits 6,5,4,3 = 0 1 0 1 = 4'b0101
        #1;
        $display("a=%b i=%d b=%b c=%b", a, i, b, c);

        $finish;
    end
endmodule
